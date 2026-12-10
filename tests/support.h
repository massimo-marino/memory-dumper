//
// support.h
//
// What the tests of memDump share:
//  - a fixture that gives every test the same global state and restores it afterwards
//  - memory with a known layout (readable and unreadable pages) to dump
//  - a reference formatter, written independently of the library, that says exactly what the
//    dump of some bytes must look like
//  - a way to run a piece of code in a child process, optionally under a seccomp filter or with
//    few file descriptors: what cannot be undone (a filter) or may kill the process stays out
//    of the test program
//
#pragma once

#include "memDump.h"
#include <gtest/gtest.h>

#include <dirent.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <signal.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mdt {  // memDump tests

using memDump::byte_t;
using memDump::uptr_t;

inline constexpr std::size_t pageSize {4096};

////////////////////////////////////////////////////////////////////////////////
// State
// Every test starts from the defaults and leaves them as it found them: the state of memDump is
// global to the program. Colours are Never, so that no test depends on the terminal it runs in
class StateFixture : public ::testing::Test {
protected:
  void SetUp() override {
    saved_ = {memDump::detail::dumpSizeLimit, memDump::detail::colorMode, memDump::detail::readMode,
              memDump::detail::autoOut, memDump::detail::autoErr};
    memDump::setMaxDumpSize(memDump::defaultMaxDumpSize);
    memDump::setColorMode(memDump::ColorMode::Never);
    memDump::resetMemoryProbing();
  }
  void TearDown() override {
    memDump::detail::dumpSizeLimit = saved_.limit;
    memDump::detail::colorMode = saved_.color;
    memDump::detail::readMode = saved_.mode;
    memDump::detail::autoOut = saved_.out;
    memDump::detail::autoErr = saved_.err;
  }

private:
  struct Saved {
    std::size_t limit;
    memDump::ColorMode color;
    memDump::detail::ReadMode mode;
    memDump::detail::Probe out, err;
  };
  Saved saved_ {};
};

// The three ways of reading memory, to run a test with each
inline constexpr memDump::detail::ReadMode allReadModes[] {
    memDump::detail::ReadMode::ProcessVm, memDump::detail::ReadMode::Pipe,
    memDump::detail::ReadMode::Unchecked};
// ... and the two that check what they read
inline constexpr memDump::detail::ReadMode checkedReadModes[] {
    memDump::detail::ReadMode::ProcessVm, memDump::detail::ReadMode::Pipe};

inline const char* name(const memDump::detail::ReadMode mode) {
  switch (mode) {
    case memDump::detail::ReadMode::ProcessVm: return "ProcessVm";
    case memDump::detail::ReadMode::Pipe: return "Pipe";
    case memDump::detail::ReadMode::Unchecked: return "Unchecked";
  }
  return "?";
}

////////////////////////////////////////////////////////////////////////////////
// Memory with a known layout
// An anonymous mapping of 'pages' pages, each readable or not. The bytes of the readable pages
// follow a pattern, so what must be dumped is known
class Mapping {
public:
  // 'readable': one entry per page
  explicit Mapping(const std::vector<bool>& readable) : pages_ {readable.size()} {
    // One more page than asked for, never readable: what follows the last page of the mapping
    // is not another mapping of the process, which could be readable
    base_ = static_cast<byte_t*>(::mmap(nullptr, (pages_ + 1) * pageSize, PROT_READ | PROT_WRITE,
                                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (base_ == MAP_FAILED) {
      throw std::runtime_error("mmap failed");
    }
    for (std::size_t i {0}; i < pages_ * pageSize; ++i) {
      base_[i] = pattern(i);
    }
    for (std::size_t p {0}; p < pages_; ++p) {
      if (!readable[p] && ::mprotect(base_ + p * pageSize, pageSize, PROT_NONE) != 0) {
        throw std::runtime_error("mprotect failed");
      }
    }
    if (::mprotect(base_ + pages_ * pageSize, pageSize, PROT_NONE) != 0) {
      throw std::runtime_error("mprotect failed");
    }
    readable_ = readable;
  }
  Mapping(const Mapping&) = delete;
  Mapping& operator=(const Mapping&) = delete;
  ~Mapping() { ::munmap(base_, (pages_ + 1) * pageSize); }

  byte_t* data() const { return base_; }
  std::size_t size() const { return pages_ * pageSize; }
  uptr_t addr(const std::size_t offset = 0) const { return reinterpret_cast<uptr_t>(base_) + offset; }
  byte_t* at(const std::size_t offset) const { return base_ + offset; }

  // The byte that is at 'offset', if it can be read
  std::optional<byte_t> expected(const std::size_t offset) const {
    if (offset >= size() || !readable_[offset / pageSize]) {
      return std::nullopt;
    }
    return pattern(offset);
  }
  std::vector<std::optional<byte_t>> expected(const std::size_t offset, const std::size_t count) const {
    std::vector<std::optional<byte_t>> bytes;
    for (std::size_t i {0}; i < count; ++i) {
      bytes.push_back(expected(offset + i));
    }
    return bytes;
  }

  // Never zero, and different in neighbouring bytes and in neighbouring pages
  static byte_t pattern(const std::size_t offset) {
    return static_cast<byte_t>(1 + (offset * 7 + offset / pageSize * 13) % 251);
  }

private:
  std::size_t pages_;
  byte_t* base_ {nullptr};
  std::vector<bool> readable_;
};

// The end of the last readable page of a mapping is followed by an unreadable one: a pointer
// 'tail' bytes before it has a range that ends exactly at the edge of the readable memory
class EdgeMapping : public Mapping {
public:
  EdgeMapping() : Mapping({true, true, false}) {}
  std::size_t edge() const { return 2 * pageSize; }  // offset of the first unreadable byte
};

////////////////////////////////////////////////////////////////////////////////
// Reference formatter: what a dump of some bytes must be, built the long way, without any of
// the helpers of the library. The numbers of the layout are written here again on purpose: if the
// layout of the library changes, the tests must say so
inline constexpr std::string_view esc {"\033[1;31m"}, escYellow {"\033[1;33m"}, escReset {"\033[0m"};

struct Expected {
  uptr_t start {0};
  std::size_t declaredSize {0};  // the number in "of N bytes"
  std::string label;
  std::vector<std::optional<byte_t>> bytes;  // the bytes that are shown: nullopt is "??"
  bool color {false};
  std::vector<std::string> notes;  // lines after the data, without "[memDump:dumpMemory] "
};

inline std::string hexOf(const std::uintmax_t value, const int digits = 1) {
  static constexpr char d[] {"0123456789ABCDEF"};
  std::string text;
  for (std::uintmax_t v {value}; v != 0; v >>= 4) {
    text.insert(text.begin(), d[v & 0xF]);
  }
  while (static_cast<int>(text.size()) < digits) {
    text.insert(text.begin(), '0');
  }
  return text;
}

inline std::string reference(const Expected& e) {
  std::string out {"[memDump:dumpMemory]"};
  out += std::string(51, '-') + "\n";
  if (!e.label.empty()) {
    out += "Type " + e.label + " of ";
  }
  out += std::to_string(e.declaredSize) + (e.declaredSize == 1 ? " byte" : " bytes");
  out += " - Memory to dump starts at: 0x" + hexOf(e.start) + "\n\n";
  out += std::string(19, ' ');
  for (unsigned i {0}; i < 16; ++i) {
    out += (i % 4 == 0 ? "   " : "  ") + hexOf(i);
  }
  const uptr_t first {e.start & ~uptr_t{15}};
  const uptr_t last {e.start + e.bytes.size() - 1};
  for (uptr_t line {first}; line <= last; line += 16) {
    out += "\n0x" + hexOf(line, 16) + ":";
    if (e.color) {
      out += esc;
    }
    for (unsigned k {0}; k < 16; ++k) {
      const uptr_t a {line + k};
      if (a % 4 == 0) {
        out += ' ';
      }
      if (a < e.start) {
        out += "   ";
        continue;
      }
      out += a == e.start ? '<' : ' ';
      const auto& b {e.bytes[a - e.start]};
      if (b) {
        out += hexOf(*b, 2);
      } else {
        out += e.color ? std::string{escYellow} + "??" + std::string{esc} : std::string{"??"};
      }
      if (a == last) {
        out += '>';
        break;
      }
    }
    if (e.color) {
      out += escReset;
    }
    if (line + 16 < line) {  // the last line of the address space
      break;
    }
  }
  for (const std::string& note : e.notes) {
    out += "\n[memDump:dumpMemory] " + note;
  }
  out += "\n" + std::string(71, '-') + "\n";
  return out;
}

// The bytes at 'p', all readable
inline std::vector<std::optional<byte_t>> bytesAt(const void* p, const std::size_t count) {
  std::vector<std::optional<byte_t>> bytes;
  const byte_t* b {static_cast<const byte_t*>(p)};
  for (std::size_t i {0}; i < count; ++i) {
    bytes.push_back(b[i]);
  }
  return bytes;
}

inline std::string nothing(const std::string_view reason) {
  return "[memDump:dumpMemory] " + std::string{reason} + ": nothing to dump\n";
}

// The "??" and the bytes of a dump, in order, without the layout: for the tests that only care
// about what is shown. Tokens are "XX" or "??"
inline std::vector<std::string> tokensOf(const std::string& dump) {
  std::vector<std::string> tokens;
  std::istringstream lines {dump};
  for (std::string line; std::getline(lines, line);) {
    if (line.rfind("0x", 0) != 0) {
      continue;
    }
    std::string rest {line.substr(line.find(':') + 1)};
    std::istringstream words {rest};
    for (std::string w; words >> w;) {
      if (!w.empty() && w.front() == '<') {
        w.erase(0, 1);
      }
      if (!w.empty() && w.back() == '>') {
        w.pop_back();
      }
      if (!w.empty()) {
        tokens.push_back(w);
      }
    }
  }
  return tokens;
}

// Do these bytes ("48 65 6C") appear, one after the other, in the data of the dumps in 'text'?
// Where a group or a line ends does not matter: it depends on the alignment of the data
inline bool showsBytes(const std::string& text, const std::string& bytes) {
  std::string joined;
  for (const std::string& token : tokensOf(text)) {
    joined += token + " ";
  }
  return (" " + joined).find(" " + bytes + " ") != std::string::npos;
}

////////////////////////////////////////////////////////////////////////////////
// Running code in another process
struct ChildOptions {
  bool denyProcessVm {false};        // process_vm_readv() fails with EPERM (a seccomp filter)
  int processVmError {0};            // ... with this error instead (ENOSYS...)
  bool denyPipeWrite {false};        // write() to a file descriptor above 2 fails with EPERM
  bool killOnProcessVm {false};      // process_vm_readv() kills the process (SECCOMP_RET_KILL)
  std::optional<rlim_t> maxOpenFiles;  // RLIMIT_NOFILE
  int reportFd {1};                  // the descriptor the child reports through; 1 unless a test needs 1 for itself
};

struct ChildResult {
  bool started {false};
  bool exited {false};  // it ended by itself (not by a signal)
  int status {0};       // the exit status, or the number of the signal
  std::string output;   // what the function returned
  bool skipped {false};  // the filter could not be installed here
};

// Runs 'fn' in a forked process and returns the text it returns. The function must not use
// GoogleTest: it is in another process
ChildResult runInChild(const std::function<std::string()>& fn, const ChildOptions& options = {});

// The number of file descriptors this process has open
inline std::size_t openFileDescriptors() {
  std::size_t count {0};
  if (DIR* d {::opendir("/proc/self/fd")}) {
    while (::readdir(d) != nullptr) {
      ++count;
    }
    ::closedir(d);
  }
  return count;  // the same constant error (".", "..", the descriptor of the directory) every time
}

}  // namespace mdt
