//
// memDump.h
//
// A memory dumper for Linux: header-only, C++20, GCC or Clang. Include this file and nothing
// else is needed
//
#pragma once

#include <algorithm>
#include <bit>
#include <cerrno>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>  // for std::cout, std::cerr and std::clog: the default stream, and the colour detection
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <streambuf>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
// POSIX: the safe reading of memory (process_vm_readv, a pipe) and isatty
#include <fcntl.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>

// The version of the library, which this file is the only source of: CMakeLists.txt reads the
// three numbers from here (keep the lines below in this form)
#define MEMDUMP_VERSION_MAJOR 2
#define MEMDUMP_VERSION_MINOR 0
#define MEMDUMP_VERSION_PATCH 0
#define MEMDUMP_DETAIL_STRINGIFY_(x) #x
#define MEMDUMP_DETAIL_STRINGIFY(x) MEMDUMP_DETAIL_STRINGIFY_(x)
#define MEMDUMP_VERSION                              \
  MEMDUMP_DETAIL_STRINGIFY(MEMDUMP_VERSION_MAJOR) "." \
  MEMDUMP_DETAIL_STRINGIFY(MEMDUMP_VERSION_MINOR) "." \
  MEMDUMP_DETAIL_STRINGIFY(MEMDUMP_VERSION_PATCH)

// The type names come from __PRETTY_FUNCTION__, which GCC and Clang have (the project is for Linux)
#if !defined(__GNUC__) && !defined(__clang__)
#error "memDump needs GCC or Clang: the type names are taken from __PRETTY_FUNCTION__"
#endif

// Everything in memDump::detail is an implementation detail, not part of the interface. It is
// all inline code in this header, so it is reachable: the unit tests look at the pieces (Reader,
// Sink, normalizeTypeName...) and at the state that the public functions change (dumpSizeLimit,
// readMode...). The state is shared by the whole program, whatever the number of files that
// include this header, and is not thread-safe
////////////////////////////////////////////////////////////////////////////////
// Not part of the interface: nothing is added to the global namespace
namespace memDump::detail {
// The name of the type T, with its const/volatile qualifiers and references, exactly as the
// compiler spells it in the text of __PRETTY_FUNCTION__ (GCC and Clang): "... [with T = const
// int]" or "... [T = const int]". GCC may add "; alias = type" for the aliases the signature
// uses, so the name ends at that ';' or, without one, at the last ']' (which can be part of an
// array type). No RTTI is needed, and nothing is allocated. Nothing is demangled: the compiler
// already gives readable names, but the two of them don't spell every type in the same way
template <typename T>
constexpr std::string_view typeName() {
  constexpr std::string_view signature {__PRETTY_FUNCTION__};
  constexpr std::string_view key {"T = "};
  constexpr std::size_t keyAt {signature.find(key)};
  static_assert(keyAt != std::string_view::npos, "unexpected __PRETTY_FUNCTION__ format: no \"T = \"");
  constexpr std::size_t begin {keyAt + key.size()};
  constexpr std::size_t semicolon {signature.find(';', begin)};
  constexpr std::size_t end {semicolon != std::string_view::npos ? semicolon : signature.rfind(']')};
  static_assert(end != std::string_view::npos && end > begin, "unexpected __PRETTY_FUNCTION__ format");
  return signature.substr(begin, end - begin);
}

// A type name written the same way by GCC and Clang (the helpers come first): spaces around
// '*', '&', '[' and the parameter list of function types ("int*", "const char* const*",
// "unsigned char [16]", "int(int)"), no "> >", no inline namespaces of the standard library
// (__cxx11, __1), anonymous namespaces as "(anonymous namespace)". What cannot be made equal
// stays as it is: default template arguments, which GCC may show and Clang doesn't, and lambdas
inline bool isWordChar(const char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

// Replaces 'from' with 'to', wherever it is a whole word (or words) and not a piece of a name: the
// "__1::" of libc++ is not the end of "lib__1::", which is a namespace of the program
inline void replaceWord(std::string& text, const std::string_view from, const std::string_view to) {
  for (std::size_t at {text.find(from)}; at != std::string::npos; at = text.find(from, at)) {
    const std::size_t after {at + from.size()};
    const bool wholeWord {(at == 0 || !isWordChar(text[at - 1])) &&
                          (after >= text.size() || !isWordChar(text[after]) || !isWordChar(from.back()))};
    if (wholeWord) {
      text.replace(at, from.size(), to);
      at += to.size();
    } else {
      ++at;
    }
  }
}

// The same for text that is not made of words ("> >"). The search goes on from inside what was
// just written, so that a match that overlaps it is found too: "> > >" is ">>>", not ">> >"
inline void replaceAll(std::string& text, const std::string_view from, const std::string_view to) {
  if (from.empty()) {
    return;
  }
  const std::size_t back {std::min(to.size(), from.size() - 1)};  // at least 'to' shrinks or the search moves on
  for (std::size_t at {text.find(from)}; at != std::string::npos; at = text.find(from, at + to.size() - back)) {
    text.replace(at, from.size(), to);
  }
}

// Is the '(' at 'open' the start of a declarator -- "(*)", "(&)", "(S::*)", "(anonymous
// namespace)", "(lambda at ...)" -- as opposed to the parameter list of a function type?
inline bool opensDeclarator(const std::string& text, const std::size_t open) {
  std::size_t depth {0};
  std::size_t close {open};
  for (; close < text.size(); ++close) {
    if (text[close] == '(') {
      ++depth;
    } else if (text[close] == ')' && --depth == 0) {
      break;
    }
  }
  const std::string_view inner {std::string_view{text}.substr(open + 1, close - open - 1)};
  const auto startsWith = [&] (const std::string_view prefix) { return inner.substr(0, prefix.size()) == prefix; };
  const auto endsWith = [&] (const std::string_view suffix) {
    return inner.size() >= suffix.size() && inner.substr(inner.size() - suffix.size()) == suffix;
  };
  return startsWith("*") || startsWith("&") || endsWith("::*") || endsWith("::&") ||
         startsWith("anonymous") || startsWith("lambda") || startsWith("unnamed");
}

inline std::string normalizeTypeName(const std::string_view name) {
  std::string text {name};
  // Spellings that differ from one compiler or library to another, to the one used here
  replaceAll(text, "{anonymous}", "(anonymous namespace)");
  replaceWord(text, "__cxx11::", "");  // libstdc++'s inline namespaces
  replaceWord(text, "__1::", "");      // libc++'s
  replaceAll(text, "> >", ">>");
  // GCC spells the integer types with an "int" and in its own order, Clang as written
  for (const auto& [gcc, clang] : {std::pair<std::string_view, std::string_view>
         {"long long unsigned int", "unsigned long long"}, {"long long int", "long long"},
         {"long unsigned int", "unsigned long"}, {"short unsigned int", "unsigned short"},
         {"long int", "long"}, {"short int", "short"}, {"__int128 unsigned", "unsigned __int128"}}) {
    replaceWord(text, gcc, clang);
  }

  // Spacing: none before '*' and '&', one after them when a word follows ("* const"), one before
  // the '[' of an array, none before the '(' of the parameters of a function type
  std::string out;
  out.reserve(text.size() + 8);
  for (std::size_t i {0}; i < text.size(); ++i) {
    const char c {text[i]};
    if (c == ' ' && i + 1 < text.size()) {
      const char next {text[i + 1]};
      if (next == '*' || next == '&' || (next == '(' && !opensDeclarator(text, i + 1))) {
        continue;
      }
    }
    if (c == '[' && !out.empty() && std::string_view{" ])("}.find(out.back()) == std::string_view::npos) {
      out.push_back(' ');
    }
    out.push_back(c);
    if ((c == '*' || c == '&') && i + 1 < text.size() && isWordChar(text[i + 1])) {
      out.push_back(' ');
    }
  }
  return out;
}

// The normalised name of T, built the first time it is asked for and kept: it is needed at
// every dump of a T*. The string is never destroyed, so that a dump written by a destructor of
// a static object (which can run after this one) still finds it
template <typename T>
const std::string& normalizedTypeName() {
  static const std::string& name {*new std::string {normalizeTypeName(typeName<T>())}};
  return name;
}
}  // namespace memDump::detail

namespace memDump {
using byte_t = unsigned char;
using uptr_t = std::uintptr_t;

inline constexpr std::string_view FGRED{"\033[1;31m"};     // ForeGround red
inline constexpr std::string_view FGGREEN{"\033[1;32m"};   // ForeGround green
inline constexpr std::string_view FGYELLOW{"\033[1;33m"};  // ForeGround yellow
inline constexpr std::string_view RESET_COLOR{"\033[0m"};

// Whether the dumps contain colour codes:
// - Auto (the default): only on std::cout / std::cerr / std::clog when they are a terminal,
//   and not when the NO_COLOR environment variable is set (to anything but empty) or TERM is
//   "dumb"; a file, a pipe or any other stream gets plain text. A standard stream whose buffer
//   was replaced (cout.rdbuf(other)) is not the terminal any more, and gets plain text too
//   (use Always if the replacement is one, or after std::ios::sync_with_stdio(false))
//   The environment and the terminal are looked at by the first dump to each of cout and
//   cerr/clog, not by every one: setColorMode() (even with Auto) makes it look again
// - Always / Never: unconditionally
enum class ColorMode { Auto, Always, Never };

// The largest number of bytes one dumpMemory() call shows (and, for a C string, looks at): a
// bigger dump is cut there, and says so. It protects against a wrong size, which would
// otherwise print megabytes (or the whole address space). The default is defaultMaxDumpSize;
// a size of 0 is taken as 1. Returns the size in use. Raise it to dump something big
inline constexpr std::size_t defaultMaxDumpSize {1024 * 1024};

namespace detail {
// At most this many bytes are shown by one call: a huge (or wrong) size must not be able to
// produce an unbounded amount of output, or keep the program busy for ever. See setMaxDumpSize()
inline std::size_t dumpSizeLimit {defaultMaxDumpSize};

// The layout of a dump. Everything that depends on it is derived from these, so changing one
// of them keeps the rest consistent
inline constexpr std::size_t bytesPerLine {16};                      // bytes on each line
inline constexpr std::size_t groupSize {4};                          // bytes in a group, separated by a space
inline constexpr int addressDigits {2 * sizeof(uptr_t)};             // hex digits of an address: 16 on 64 bits
inline constexpr int prefixWidth {2 + addressDigits + 1};            // "0x", the address, ':'
inline constexpr int ruleWidth {prefixWidth + 3 * bytesPerLine + bytesPerLine / groupSize};  // width of a full line
inline constexpr uptr_t lineMask {~uptr_t{bytesPerLine - 1}};        // rounds an address down to a line start
static_assert(std::has_single_bit(bytesPerLine), "bytesPerLine must be a power of two: lineMask relies on it");
static_assert(bytesPerLine % groupSize == 0, "a line must be made of whole groups");
inline constexpr std::string_view tag {"[memDump:dumpMemory]"};

// A dump is called between a failing call and the test of errno, and reads memory, asks about
// terminals and writes: whatever fails there must not be seen by the caller
class ErrnoGuard {
public:
  ErrnoGuard() : saved_ {errno} {}
  ~ErrnoGuard() { errno = saved_; }
  ErrnoGuard(const ErrnoGuard&) = delete;
  ErrnoGuard& operator=(const ErrnoGuard&) = delete;
private:
  int saved_;
};

inline ColorMode colorMode {ColorMode::Auto};

// What Auto decided for the standard streams: the environment and the terminal are looked at
// once, not by every dump; setColorMode() makes it look again
enum class Probe : signed char { Unknown, No, Yes };
inline Probe autoOut {Probe::Unknown};
inline Probe autoErr {Probe::Unknown};

// The buffers the standard streams were made with: a stream whose buffer was replaced (to a
// file, a string...) no longer writes to the terminal, whatever file descriptor 1 is
inline const std::streambuf* const coutBuffer {std::cout.rdbuf()};
inline const std::streambuf* const cerrBuffer {std::cerr.rdbuf()};
inline const std::streambuf* const clogBuffer {std::clog.rdbuf()};

inline bool autoColor(Probe& known, const int fd) {
  if (known == Probe::Unknown) {
    const char* const noColor {std::getenv("NO_COLOR")};
    const char* const term {std::getenv("TERM")};
    const bool allowed {!(noColor != nullptr && *noColor != '\0') &&
                        !(term != nullptr && std::string_view{term} == "dumb")};
    known = allowed && isatty(fd) == 1 ? Probe::Yes : Probe::No;
  }
  return known == Probe::Yes;
}

// The colour codes of one dump: all empty when there are no colours, so the code that writes
// the dump doesn't care
struct Palette {
  std::string_view red, yellow, reset;
};
inline constexpr Palette colored {FGRED, FGYELLOW, RESET_COLOR};
inline constexpr Palette plain {};

// How the bytes are read. Memory cannot be accessed with a plain load unless it is known to be
// readable, so the kernel does the copy and reports failure for memory that cannot be read:
// - ProcessVm: process_vm_readv() on this very process
// - Pipe: the memory is written to a pipe with write(), which fails with EFAULT the same
//   way, and read back from it. It is used when process_vm_readv() does not exist or is
//   forbidden (ENOSYS, or EPERM from a seccomp filter, as in many containers)
// - Unchecked: nothing could probe the memory, so the caller's range is read directly. This is
//   the last resort: a wrong size or a string without terminator can crash the program, and
//   every dump says so
// The mode is lowered when a way of reading is found not to work, so that the following dumps
// don't try it again, and raised only by resetMemoryProbing(): a filter does not change
// during the run. Running out of file descriptors is not such a case: it is no reason to give
// up for good, and only that dump reads unchecked
enum class ReadMode { ProcessVm, Pipe, Unchecked };
inline ReadMode readMode {ReadMode::ProcessVm};

}  // namespace detail

inline std::string versionInfo() {
  return std::string {"memDump: Version "} + MEMDUMP_VERSION;
}

// std::cout
inline std::ostream& defaultStream() { return std::cout; }

inline ColorMode setColorMode(const ColorMode mode) {
  detail::autoOut = detail::autoErr = detail::Probe::Unknown;  // look at the environment and the terminal again
  return detail::colorMode = mode;
}

// True when a dump written to 'os' would have colours with the current mode; to colour other
// output the same way (FGGREEN etc. are plain strings)
inline bool useColor(const std::ostream& os = defaultStream()) {
  const detail::ErrnoGuard errnoGuard;
  if (detail::colorMode != ColorMode::Auto) {
    return detail::colorMode == ColorMode::Always;
  }
  // Only the standard streams, still writing where they were made to, are known to be a
  // terminal: anything else is plain text
  if (&os == &std::cout && os.rdbuf() == detail::coutBuffer) {
    return detail::autoColor(detail::autoOut, STDOUT_FILENO);
  }
  if ((&os == &std::cerr && os.rdbuf() == detail::cerrBuffer) ||
      (&os == &std::clog && os.rdbuf() == detail::clogBuffer)) {
    return detail::autoColor(detail::autoErr, STDERR_FILENO);
  }
  return false;
}

inline std::size_t setMaxDumpSize(const std::size_t newSize) {
  // At least one byte; and one less than the maximum of size_t, as the C string scan looks at
  // one byte more than it dumps, to tell whether the string goes on
  return detail::dumpSizeLimit = std::clamp<std::size_t>(newSize, 1, std::numeric_limits<std::size_t>::max() - 1);
}

// How the bytes of a dump are read, without trusting the caller's pointer and size:
// process_vm_readv() first; if the system doesn't allow it (an old kernel, a seccomp filter as
// in many containers), a pipe is used instead; if even that is not possible, the bytes are
// read directly, which can crash on a wrong size, and each dump says so. A way that doesn't
// work is not tried again by the next dumps. This forgets that, and tries them all again from
// the first: after a filter was lifted, or in a test
inline void resetMemoryProbing() { detail::readMode = detail::ReadMode::ProcessVm; }

// see: https://en.cppreference.com/w/cpp/types/endian
// since C++20
inline void checkEndianness(std::ostream& os = defaultStream()) {
  const detail::ErrnoGuard errnoGuard;
  const std::string_view text {std::endian::native == std::endian::little ? "\ncheckEndianness: little-endian\n" :
                               std::endian::native == std::endian::big    ? "\ncheckEndianness: big-endian\n"    :
                                                                            "\ncheckEndianness: mixed-endian\n"};
  os.write(text.data(), static_cast<std::streamsize>(text.size()));
  os.flush();
}


namespace detail {
// Reads the bytes to dump without ever trusting the caller's pointer and size: a size larger
// than the real object, or a string without terminator, may run into memory that is not
// mapped or not readable, and a plain load there would crash the program (or be flagged by a
// sanitizer). Bytes that cannot be read are shown as ??
// Memory is copied one chunk at a time, one system call per chunk: a chunk is the part of an
// aligned 4 KiB block that is asked for, so it lies inside one page and is either entirely
// readable or not at all. Only the bytes that can be asked for are copied: a one-byte object
// costs one byte, not 4 KiB
class Reader {
public:
  // 'origin' is the lowest address that will be asked for, and 'length' the number of bytes,
  // from there, that can be: nothing outside that range is ever read
  Reader(const void* origin, const std::size_t length) :
    origin_ {static_cast<const byte_t*>(origin)},
    originAddr_ {reinterpret_cast<uptr_t>(origin)},
    lastAddr_ {length == 0 || length - 1 > std::numeric_limits<uptr_t>::max() - originAddr_
               ? std::numeric_limits<uptr_t>::max() : originAddr_ + (length - 1)} {}

  // The pipe of the fallback, if it was needed, lives as long as the reader
  ~Reader() { closePipe(); }

  // Not copyable: it holds a 4 KiB buffer and file descriptors, and a copy would have nothing to gain
  Reader(const Reader&) = delete;
  Reader& operator=(const Reader&) = delete;

  // Were bytes read without any check, for the whole run or only by this reader?
  bool unchecked() const { return unchecked_ || readMode == ReadMode::Unchecked; }

  // The byte at address 'a' (not below 'origin'), or nothing if it cannot be read
  std::optional<byte_t> at(const uptr_t a) {
    if (!unchecked() && a - from_ >= length_) {  // not in the chunk (a single test: length_ is 0 until one is loaded)
      load(a);
    }
    if (unchecked()) {
      return origin_[a - originAddr_];
    }
    return readable_ ? std::optional<byte_t>{chunk_[a - base_]} : std::nullopt;
  }

  // The bytes from address 'a' to the end of the chunk that holds it (or of the range that can
  // be asked for), or nothing if they cannot be read: a whole run of bytes at once, for the
  // scan of a C string. 'a' must lie in the range given to the constructor
  std::optional<std::span<const byte_t>> block(const uptr_t a) {
    if (!unchecked() && a - from_ >= length_) {
      load(a);
    }
    if (unchecked()) {
      const std::size_t count {static_cast<std::size_t>(std::min<uptr_t>(lastAddr_ - a, chunkSize - 1)) + 1};
      return std::span<const byte_t>{origin_ + (a - originAddr_), count};
    }
    if (!readable_) {
      return std::nullopt;
    }
    return std::span<const byte_t>{chunk_ + (a - base_), static_cast<std::size_t>(from_ + length_ - a)};
  }

private:
  static constexpr std::size_t chunkSize {4096};  // a power of two, not above the page size
  static_assert(std::has_single_bit(chunkSize), "the chunk size must be a power of two: it is used as a mask");
  static_assert(chunkSize <= 4096, "a chunk must lie inside one page, and 4 KiB is the smallest page size of Linux");

  // Loads the chunk that holds 'a': the part of the aligned block of 'a' that lies in the range
  // that can be asked for (a request outside that range is a mistake of the caller, and gets its
  // whole block, which is safe all the same). If no way of reading works, the reading becomes
  // unchecked (for the whole run, or only for this reader) and no chunk is loaded
  void load(const uptr_t a) {
    const uptr_t base {a & ~(chunkSize - 1)};
    const uptr_t blockEnd {base + (chunkSize - 1)};
    const uptr_t from {originAddr_ > base && originAddr_ <= a ? originAddr_ : base};
    const uptr_t to {lastAddr_ < blockEnd && lastAddr_ >= a ? lastAddr_ : blockEnd};
    Result result {readMode == ReadMode::ProcessVm ? viaProcessVm(base, from, to) : viaPipe(base, from, to)};
    if (result == Result::Unavailable && readMode == ReadMode::ProcessVm) {
      readMode = ReadMode::Pipe;
      result = viaPipe(base, from, to);
    }
    if (result == Result::Unavailable) {
      readMode = ReadMode::Unchecked;
      return;
    }
    if (result == Result::NoResources) {
      unchecked_ = true;
      return;
    }
    base_ = base;
    from_ = from;
    length_ = to - from + 1;
    readable_ = result == Result::Readable;
  }

  // Unavailable: the way of reading does not work at all, as opposed to the memory being
  // unreadable; NoResources: it could not be set up just now (no file descriptors left)
  enum class Result { Readable, Unreadable, Unavailable, NoResources };

  // The bytes from 'from' to 'to' (included), which lie in the block starting at 'base', are
  // copied to their place in chunk_
  Result viaProcessVm(const uptr_t base, const uptr_t from, const uptr_t to) {
    const std::size_t length {to - from + 1};
    if (pid_ == 0) {
      pid_ = getpid();  // only needed by this way of reading, and only once per reader
    }
    const iovec local  {chunk_ + (from - base), length};
    // The only place where an address becomes a pointer again: it is not
    // dereferenced here, the kernel receives the number
    const iovec remote {reinterpret_cast<void*>(from), length};
    ssize_t n {};
    do {
      n = process_vm_readv(pid_, &local, 1, &remote, 1, 0);
    } while (n < 0 && errno == EINTR);
    if (n < 0 && isMissing(errno)) {
      return Result::Unavailable;
    }
    // Any other failure (EFAULT, ENOMEM, EINVAL...) says something about this chunk only
    return n == static_cast<ssize_t>(length) ? Result::Readable : Result::Unreadable;
  }

  // The error of a system call says that the way of reading is not there at all (a filter or an
  // old kernel refuses the call), or something else: a chunk that cannot be read, a shortage
  // of memory, of descriptors... that is no reason to give up on the way for good
  static bool isMissing(const int error) { return error == ENOSYS || error == EPERM || error == EACCES; }

  void closePipe() {
    for (int& fd : pipe_) {
      if (fd >= 0) {
        close(fd);
        fd = -1;
      }
    }
  }

  // The same, through a pipe. Unavailable only if a system call is refused; EFAULT, as any
  // other error, says something about this chunk, which then is shown as unreadable
  Result viaPipe(const uptr_t base, const uptr_t from, const uptr_t to) {
    const std::size_t length {to - from + 1};
    byte_t* const destination {chunk_ + (from - base)};
    if (pipe_[0] < 0 && pipe2(pipe_, O_CLOEXEC | O_NONBLOCK) != 0) {
      pipe_[0] = pipe_[1] = -1;
      return isMissing(errno) ? Result::Unavailable : Result::NoResources;
    }
    // syscall() and not write(): the sanitizers would check that the memory is the caller's
    ssize_t written {};
    do {
      written = ::syscall(SYS_write, pipe_[1], reinterpret_cast<void*>(from), length);
    } while (written < 0 && errno == EINTR);
    if (written < 0) {
      return isMissing(errno) ? Result::Unavailable : Result::Unreadable;
    }
    // Take back what went in: a chunk is smaller than the capacity of a pipe, so it always fits
    std::size_t got {0};
    while (got < static_cast<std::size_t>(written)) {
      const ssize_t n {read(pipe_[0], destination + got, static_cast<std::size_t>(written) - got)};
      if (n > 0) {
        got += static_cast<std::size_t>(n);
      } else if (n == 0 || errno != EINTR) {
        // Whatever is left in the pipe would come out in front of the next chunk: start again
        // with a new one
        closePipe();
        return n < 0 && isMissing(errno) ? Result::Unavailable : Result::Unreadable;
      }
    }
    return got == length ? Result::Readable : Result::Unreadable;
  }

  const byte_t* origin_;
  uptr_t originAddr_;
  uptr_t lastAddr_;
  pid_t pid_ {0};  // asked for at the first read with process_vm_readv()
  int pipe_[2] {-1, -1};  // opened by the first read through the pipe
  bool unchecked_ {false};  // this reader could not set up a way of reading safely
  bool readable_ {false};
  uptr_t base_ {};  // start of the aligned block the chunk belongs to
  uptr_t from_ {};  // the chunk is the length_ bytes from from_: the only ones loaded
  std::size_t length_ {0};
  byte_t chunk_[chunkSize];  // not cleared: only bytes that were copied into it are ever returned
};

// The text of a dump is formatted by hand into a buffer, which is written to the stream in
// pieces of about flushAt bytes: no stream formatting machinery per byte, and a big dump is
// never held in memory as a whole. Only unformatted writes reach the stream, so its formatting
// state (width, fill, base...) is never looked at, nor changed
class Sink {
public:
  explicit Sink(std::ostream& os) : os_ {os} { buffer_.reserve(flushAt + extra); }
  Sink(const Sink&) = delete;
  Sink& operator=(const Sink&) = delete;

  void put(const char c) { buffer_.push_back(c); }
  void put(const std::string_view text) { buffer_.append(text); }
  void put(const std::size_t count, const char c) { buffer_.append(count, c); }

  // In decimal
  void decimal(const std::size_t value) {
    char text[24];  // enough for 64 bits
    buffer_.append(text, std::to_chars(text, text + sizeof text, value).ptr);
  }

  // A byte, on two uppercase hexadecimal digits: the hot path of a dump
  void byte(const byte_t value) {
    buffer_.push_back(hexDigits[value >> 4]);
    buffer_.push_back(hexDigits[value & 0xF]);
  }

  // In uppercase hexadecimal, on 'digits' digits at least (zero-padded)
  void hex(const uptr_t value, const int digits) {
    const int needed {(std::bit_width(value) + 3) / 4};
    const int count {std::max(digits, needed)};
    for (int i {count - 1}; i >= 0; --i) {
      buffer_.push_back(i < addressDigits ? hexDigits[(value >> (4 * i)) & 0xF] : '0');  // never shift by 64 or more
    }
  }

  // The data of a dump line is written between lines, when the buffer is big enough; false if
  // the stream has failed, in which case nothing more is worth formatting
  bool flushIfFull() { return buffer_.size() < flushAt || flush(); }

  // Writes what is left, and flushes the stream: a dump is most useful just before a crash, and
  // what is still in the buffer of a stream that is a file or a pipe would die with the program
  bool finish() {
    flush();
    os_.flush();
    return static_cast<bool>(os_);
  }

private:
  bool flush() {
    os_.write(buffer_.data(), static_cast<std::streamsize>(buffer_.size()));
    buffer_.clear();
    return static_cast<bool>(os_);
  }

  static constexpr std::size_t flushAt {64 * 1024};
  static constexpr std::size_t extra {1024};  // room for what is added after the last check
  static constexpr char hexDigits[] {"0123456789ABCDEF"};

  std::ostream& os_;
  std::string buffer_;
};

// The bytes of a C string, which were all read (and are all readable) when its length was
// measured: the dump takes them from here instead of reading the string a second time
class Measured {
public:
  Measured(const std::string& bytes, const uptr_t first, const bool unchecked) :
    bytes_ {bytes}, first_ {first}, unchecked_ {unchecked} {}
  std::optional<byte_t> at(const uptr_t a) const { return static_cast<byte_t>(bytes_[a - first_]); }
  bool unchecked() const { return unchecked_; }  // were the bytes read without any check?

private:
  const std::string& bytes_;
  uptr_t first_;
  bool unchecked_;
};

// A one-line message, written as it is: unformatted, so that the width, fill and flags of the
// stream do not touch it, and flushed
inline void note(std::ostream& os, const std::string_view text) {
  std::string line {tag};
  line.append(1, ' ').append(text).append(1, '\n');
  os.write(line.data(), static_cast<std::streamsize>(line.size()));
  os.flush();
}

// "1 byte", "2 bytes": the number, and the noun that goes with it
inline std::string bytesText(const std::size_t count) {
  return std::to_string(count) + (count == 1 ? " byte" : " bytes");
}

// Says why there is nothing to dump at 'ptr', if so: that is decided before anything is set up
inline bool nothingToDump(const void* ptr, const std::size_t size, std::ostream& os) {
  const char* reason {nullptr};
  if (ptr == nullptr) {
    reason = "null pointer";
  } else if (size == 0) {
    reason = "zero size";
  } else if (size - 1 > std::numeric_limits<uptr_t>::max() - reinterpret_cast<uptr_t>(ptr)) {
    // The last byte, start + size - 1, must exist: a range ending exactly at the top address is fine
    reason = "the range goes past the end of the address space";
  }
  if (reason != nullptr) {
    note(os, std::string{reason} + ": nothing to dump");
  }
  return reason != nullptr;
}

// Formats the dump of the 'size' bytes at 'ptr', which 'source' (a Reader, or the Measured bytes
// of a string) gives one by one with at(): bytes that cannot be read are shown as ??.
// There is something to dump: see nothingToDump()
template <typename Source>
bool dump(Source& source,
          const void* ptr,
          const std::size_t size,
          const std::string_view label,
          std::ostream& os) {
  const uptr_t start {reinterpret_cast<uptr_t>(ptr)};  // first byte of the data to dump
  const std::size_t shown {std::min(size, dumpSizeLimit)};  // number of bytes actually dumped
  const uptr_t last {start + shown - 1};  // last byte of the data to dump

  const Palette& palette {useColor(os) ? colored : plain};
  Sink out {os};
  out.put(tag);
  out.put(ruleWidth - tag.size(), '-');
  out.put('\n');
  if (!label.empty()) {
    out.put("Type ");
    out.put(label);
    out.put(" of ");
  }
  out.decimal(size);
  out.put(size == 1 ? " byte" : " bytes");
  out.put(" - Memory to dump starts at: 0x");
  out.hex(start, 1);
  out.put("\n\n");

  // Print the offsets along the top row (in hex, two columns wide), with a space between every
  // 4 bytes
  out.put(prefixWidth, ' ');
  for (unsigned i {0}; i < bytesPerLine; ++i) {
    // a space before the offset, which is two columns wide: its single digit is right-aligned
    out.put(i % groupSize == 0 ? "   " : "  ");
    out.hex(i, 1);
  }

  // Lines are aligned to bytesPerLine-byte addresses; the positions before 'start' (unaligned start) are
  // left blank, and the dump ends right after 'last': no byte outside the object is printed
  // 'last' can be the very last address, which '++a' would wrap past, so the loop stops on it
  bool streamOk {true};
  for (uptr_t a {start & lineMask};; ++a) {
    if (a % bytesPerLine == 0) {
      if (a != (start & lineMask)) {
        out.put(palette.reset);  // ends the previous line
        if (!out.flushIfFull()) {
          streamOk = false;
          break;
        }
      }
      out.put("\n0x");
      out.hex(a, addressDigits);
      out.put(':');
      out.put(palette.red);
    }
    if (a % groupSize == 0) {
      out.put(' ');
    }
    if (a < start) {  // unaligned start: the positions before the object are left blank
      out.put("   ");
      continue;
    }
    // The data is highlighted and enclosed in '<' '>'; '<' replaces the space
    // before the first byte, '>' follows the last one
    out.put(a == start ? '<' : ' ');
    if (const auto value {source.at(a)}) {
      out.byte(*value);
    } else {
      out.put(palette.yellow);
      out.put("??");
      out.put(palette.red);  // that byte cannot be read
    }
    if (a == last) {
      out.put('>');
      out.put(palette.reset);
      break;
    }
  }
  if (!streamOk) {
    return false;
  }
  if (source.unchecked()) {
    out.put("\n[memDump:dumpMemory] memory cannot be probed here: the bytes were read unchecked");
  }
  if (shown < size) {
    out.put("\n[memDump:dumpMemory] output truncated: ");
    out.decimal(shown);
    out.put(" of ");
    out.decimal(size);
    out.put(" bytes shown (the limit is set by setMaxDumpSize)");
  }
  out.put('\n');
  out.put(ruleWidth, '-');
  out.put('\n');
  return out.finish();
}  // dump

inline bool dumpCString(const char* const a, std::ostream& os) {
  const ErrnoGuard errnoGuard;
  if (a == nullptr) {
    note(os, "null C string: nothing to dump");
    return false;
  }

  // The length is found with the safe reader, so a string without terminator cannot be
  // read past the end of readable memory; at most dumpSizeLimit bytes are looked at (plus the
  // one that tells whether the string goes on), which is all that would be dumped anyway.
  // The bytes are kept, so that the dump doesn't read the string again
  Reader reader {a, dumpSizeLimit + 1};
  const uptr_t first {reinterpret_cast<uptr_t>(a)};
  std::string bytes;
  std::size_t length {0};
  bool terminated {false};
  bool tooLong {false};
  // A run of bytes at a time, and the terminator is looked for with memchr. At most
  // dumpSizeLimit + 1 bytes are looked at: the last one is not dumped, it only tells that the
  // string goes on
  while (length <= std::numeric_limits<uptr_t>::max() - first) {
    const auto run {reader.block(first + length)};
    if (!run) {
      break;
    }
    const std::size_t looked {std::min(run->size(), dumpSizeLimit + 1 - length)};
    const auto* const text {reinterpret_cast<const char*>(run->data())};
    if (const void* const end {std::memchr(text, 0, looked)}) {
      const std::size_t count {static_cast<std::size_t>(static_cast<const char*>(end) - text)};
      bytes.append(text, count);
      length += count;
      terminated = true;
      break;
    }
    if (length + looked > dumpSizeLimit) {  // the byte that is not dumped is not a terminator
      bytes.append(text, looked - 1);
      length += looked - 1;
      tooLong = true;
      break;
    }
    bytes.append(text, looked);
    length += looked;
  }
  if (length == 0) {  // one message, the reason being whether the string is empty or unreadable
    note(os, std::string{terminated ? "empty C string" : "C string not readable"} + ": nothing to dump");
    return false;
  }
  if (tooLong) {
    note(os, "C string longer than " + bytesText(dumpSizeLimit) + ": dumping its first " + bytesText(length) +
                 " (the limit is set by setMaxDumpSize)");
  } else if (!terminated) {
    note(os, "C string without terminator in readable memory: dumping its " + std::to_string(length) +
                 " readable " + (length == 1 ? "byte" : "bytes"));
  }
  Measured measured {bytes, first, reader.unchecked()};
  // A string is known to be chars: "const char[5]" is true here, unlike for any other pointer
  const std::string label {length == 1 ? "const char" : "const char[" + std::to_string(length) + "]"};
  return dump(measured, a, length, label, os);
}
}  // namespace detail

// See: https://jrruethe.github.io/blog/2015/08/23/placement-new/ for original code;
// The link above was not found on Feb 2025, it's been archived here last time:
// https://web.archive.org/web/20210728162751/https://jrruethe.github.io/blog/2015/08/23/placement-new/
// The code below is simpler than the original one and dumps exactly the 'size'
// bytes starting at 'ptr' and nothing else: no memory before or after them is
// ever read. Each of those bytes is read with the Reader above, so a 'size' larger
// than the real object cannot crash the program; for a pointer to an object 'size'
// is sizeof(object) (see the overloads below), so it matches the real object
inline bool dumpMemory(const void* ptr,
                       const std::size_t size,
                       const std::string_view label = "",
                       std::ostream& os = defaultStream()) {
  const detail::ErrnoGuard errnoGuard;
  if (detail::nothingToDump(ptr, size, os)) {
    return false;
  }
  detail::Reader reader {ptr, std::min(size, detail::dumpSizeLimit)};  // no more than that is dumped
  return detail::dump(reader, ptr, size, label, os);
}  // dumpMemory

// The 'size' bytes at 'ptr', which may point to anything: an object, a function, void, volatile
// or incomplete types included. A first argument that is not a pointer is not accepted here
namespace detail {
template <typename T>
concept Sized = requires { sizeof(T); };  // a complete object type: not void, a function, incomplete

// The address a pointer to anything holds
template <typename P>
const void* addressOf(P ptr) {
  if constexpr (std::is_function_v<std::remove_pointer_t<P>>) {
    return reinterpret_cast<const void*>(ptr);  // conditionally-supported: fine on Linux
  } else {
    return const_cast<const void*>(static_cast<const volatile void*>(ptr));
  }
}
}  // namespace detail

// The dumpMemory() functions return true when a dump was written (bytes that cannot be read
// are shown as ??), and false when there was nothing to dump (the reason is printed to 'os') or
// when 'os' failed while the dump was written. 'label' is shown as the type of the data when
// it is not empty

namespace detail {
// The dump of 'size' bytes starting at a T*, with the "Type ..." label. The bytes are a T when
// 'size' is sizeof(T), and "k elements" of T when it is k times that: the label describes the
// pointer type and the size that were given, nothing else, as a pointer cannot tell whether the
// memory after the first T is really more of them. Nothing is said when the size is not a whole
// number of T: a label that is not true is worse than none. void, functions and incomplete
// types have no size: just the name.
// Whether T is complete is a template parameter with a default, so that it is part of the name
// of the function that is instantiated: a type that is incomplete in one translation unit and
// complete in another then gets two functions, instead of one that means two things (which the
// linker would merge into whichever it met first). A constraint is not enough for that: GCC
// does not put it in the name
template <typename T, bool Complete = Sized<T>>
bool dumpTyped(const void* address, std::size_t size, std::ostream& os) {
  const std::string& name {normalizedTypeName<T>()};  // no allocation: it is kept
  if constexpr (Complete) {
    if (size == sizeof(T)) {
      return dumpMemory(address, size, name, os);
    }
    if (size != 0 && size % sizeof(T) == 0) {  // (nothing to dump for a size of 0: no label to build)
      std::string label;
      label.reserve(name.size() + 32);  // one allocation
      label.append(name).append(" (").append(std::to_string(size / sizeof(T))).append(" elements)");
      return dumpMemory(address, size, label, os);
    }
    return dumpMemory(address, size, "", os);
  } else {
    return dumpMemory(address, size, name, os);
  }
}
}  // namespace detail

// ('Complete' is explained at dumpTyped)
template <typename T, bool Complete = detail::Sized<std::remove_pointer_t<T>>>
  requires std::is_pointer_v<T>
bool dumpMemory(T ptr, std::size_t size, std::ostream& os = defaultStream()) {
  return detail::dumpTyped<std::remove_pointer_t<T>, Complete>(detail::addressOf(ptr), size, os);
}

// What dumpMemory(x) dumps depends on what x is, and only on that:
//  - a pointer to an object: the object, sizeof(*ptr) bytes, so the size can't be wrong
//    (a pointer to a polymorphic base dumps the base subobject: the dynamic type is not known)
//  - a smart pointer (std::unique_ptr, std::shared_ptr) to a single object: that object, as above
//    (a smart pointer to char dumps that one char, not a string)
//  - a char pointer (char*, const char*): the C string, without its terminator
//  - a contiguous container (std::vector, std::string, std::string_view, std::span...): its
//    elements, data() .. data()+size(), not the container object. std::array and C arrays are
//    plain objects and fall under the next rule; containers that are not contiguous (list,
//    deque, map, vector<bool>) are dumped as the object they are, since they have no single
//    block of elements
//  - an array, or any other variable or temporary: its own bytes, sizeof(x) of them
//    (a char array is therefore dumped whole, a string literal's terminator included)
// A pointer that says nothing about the size of what it points to (void*, a pointer to a
// function, to unsigned char, signed char, char8_t or std::byte) is rejected at compile
// time: give the size, dumpMemory(ptr, size), or dump the pointer variable with
// dumpMemory(&ptr)
namespace detail {
template <typename T>
inline constexpr bool isByteLike = std::is_same_v<std::remove_cv_t<T>, char> ||
                                   std::is_same_v<std::remove_cv_t<T>, signed char> ||
                                   std::is_same_v<std::remove_cv_t<T>, unsigned char> ||
                                   std::is_same_v<std::remove_cv_t<T>, char8_t> ||
                                   std::is_same_v<std::remove_cv_t<T>, std::byte>;

template <typename P>
concept ObjectPointer = std::is_pointer_v<P> &&
                        std::is_object_v<std::remove_pointer_t<P>> &&
                        !isByteLike<std::remove_pointer_t<P>> &&
                        requires { sizeof(std::remove_pointer_t<P>); };  // complete type

template <typename P>
concept CharPointer = std::is_pointer_v<P> &&
                      std::is_same_v<std::remove_cv_t<std::remove_pointer_t<P>>, char>;

// A pointer to something whose size is not known from its type (incomplete types included)
template <typename P>
concept SizelessPointer = std::is_pointer_v<P> && !ObjectPointer<P> && !CharPointer<P>;

// The smart pointers dumpMemory() looks through, with the type they point to
template <typename>
struct SmartTraits {
  static constexpr bool isSmart {false};
};
template <typename T, typename D>
struct SmartTraits<std::unique_ptr<T, D>> {
  static constexpr bool isSmart {true};
  using pointee = T;
};
template <typename T>
struct SmartTraits<std::shared_ptr<T>> {
  static constexpr bool isSmart {true};
  using pointee = T;
};

template <typename P>
concept SmartPointer = SmartTraits<P>::isSmart;

template <typename>
inline constexpr bool alwaysFalse = false;

}  // namespace detail

template <typename P>
  requires detail::ObjectPointer<std::remove_cvref_t<P>>
bool dumpMemory(P&& ptr, std::ostream& os = defaultStream()) {
  return dumpMemory(ptr, sizeof(std::remove_pointer_t<std::remove_cvref_t<P>>), os);
}

template <typename P>
  requires detail::CharPointer<std::remove_cvref_t<P>>
bool dumpMemory(P&& str, std::ostream& os = defaultStream()) {
  // volatile is dropped: the string is copied by the kernel, no volatile object is accessed
  return detail::dumpCString(const_cast<const char*>(str), os);
}

template <typename P>
  requires detail::SizelessPointer<std::remove_cvref_t<P>>
bool dumpMemory(P&&, std::ostream& = defaultStream()) {
  static_assert(detail::alwaysFalse<P>,
                "dumpMemory(ptr): the size of what ptr points to is not known (void*, incomplete type, function "
                "or byte pointer): use dumpMemory(ptr, size), or dumpMemory(&ptr) for the pointer itself");
  return false;
}

template <typename P>
  requires detail::SmartPointer<std::remove_cvref_t<P>>
bool dumpMemory(P&& smart, std::ostream& os = defaultStream()) {
  using pointee = typename detail::SmartTraits<std::remove_cvref_t<P>>::pointee;
  using raw = decltype(smart.get());  // not a plain pointer when the deleter has its own pointer type
  constexpr bool dumpable {std::is_pointer_v<raw> && std::is_object_v<pointee> &&
                           !std::is_array_v<pointee> && detail::Sized<pointee>};
  static_assert(dumpable,
                "dumpMemory(smart pointer): it must own a single complete object, held by a plain "
                "pointer (not void, a function, an array whose length is not known, an incomplete "
                "type): use dumpMemory(smart.get(), size)");
  if constexpr (dumpable) {  // after a failed static_assert, no second error from what follows
    return dumpMemory(smart.get(), sizeof(pointee), os);
  } else {
    return false;
  }
}

namespace detail {
// What can be dumped by value: a complete object that is not a stream (whose state is not
// data) and not nullptr, which has no bytes worth showing. Arrays are included
// The completeness test comes first: std::is_base_of_v can't be asked about an incomplete type,
// and that one must reach the message of the refusing overload, not an error in <type_traits>
template <typename T>
concept ValueDumpable = requires { sizeof(T); } &&  // complete object type: not void, a function...
                        !std::is_pointer_v<T> && !SmartPointer<T> &&
                        !std::is_base_of_v<std::ios_base, T> &&
                        !std::is_same_v<T, std::nullptr_t>;
}  // namespace detail

namespace detail {
// A class that owns or views one contiguous block of elements and says where it is and how
// many there are. Fixed-size aggregates (std::array: tuple-like) and C arrays are excluded:
// they ARE their elements, and are dumped by value
template <typename T>
concept ContiguousContainer =
    requires { sizeof(T); } && !std::is_array_v<T> && !std::is_pointer_v<T> &&
    !requires { std::tuple_size<T>::value; } &&
    requires(T& c) {
      { c.data() } -> std::convertible_to<const void*>;
      { c.size() } -> std::convertible_to<std::size_t>;
      requires std::is_object_v<std::remove_pointer_t<decltype(c.data())>>;
      requires std::contiguous_iterator<decltype(c.begin())>;
    };
}  // namespace detail

// A contiguous container: its elements, labelled "<container type> (N elements)"
template <typename C>
  requires detail::ContiguousContainer<std::remove_cvref_t<C>>
bool dumpMemory(C&& container, std::ostream& os = defaultStream()) {
  using Elem = std::remove_pointer_t<decltype(container.data())>;
  const std::size_t count = static_cast<std::size_t>(container.size());
  std::string label;
  if (count != 0) {  // no label for an empty one: nothing is dumped
    const std::string& name = detail::normalizedTypeName<std::remove_cvref_t<C>>();
    const std::string number = std::to_string(count);
    const std::string_view unit = count == 1 ? " element)" : " elements)";
    label.reserve(name.size() + 2 + number.size() + unit.size());
    label.append(name).append(" (").append(number).append(unit);
  }
  // An empty container is reported as zero size, not as a null pointer (data() may be null)
  const void* address = count == 0 ? static_cast<const void*>(std::addressof(container))
                                   : static_cast<const void*>(container.data());
  return dumpMemory(address, count * sizeof(Elem), label, os);
}

// Everything else is dumped by value: the bytes of the variable (or temporary) itself
template <typename T>
  requires (detail::ValueDumpable<std::remove_cvref_t<T>> &&
            !detail::ContiguousContainer<std::remove_cvref_t<T>>)
bool dumpMemory(T&& var, std::ostream& os = defaultStream()) {
  return dumpMemory(std::addressof(var), sizeof(var), os);
}

// ... and what cannot is refused with a message, instead of dumping meaningless bytes
template <typename T>
  requires (!detail::ValueDumpable<std::remove_cvref_t<T>> &&
            !std::is_pointer_v<std::remove_cvref_t<T>> &&
            !detail::SmartPointer<std::remove_cvref_t<T>>)
bool dumpMemory(T&&, std::ostream& = defaultStream()) {
  static_assert(detail::alwaysFalse<T>,
                "dumpMemory(x): x cannot be dumped: streams, nullptr, functions and incomplete "
                "types have no data bytes to show");
  return false;
}
}  // namespace memDump
