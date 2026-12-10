# memDump

memDump is a memory dumper for Linux. It prints the bytes of an object, an array, a
container, a C string or any range of memory as a hex dump, with addresses, a type label and
optional colours, and it never trusts the pointer or the size it is given: a wrong size
shows `??` for the bytes that cannot be read instead of crashing the program.

The library is **one header, `memDump.h`**, written in C++20. Nothing has to be built or linked
to use it.

```
[memDump:dumpMemory]---------------------------------------------------
Type std::vector<int> (3 elements) of 12 bytes - Memory to dump starts at: 0x5609FBFEA2E0

                      0  1  2  3   4  5  6  7   8  9  A  B   C  D  E  F
0x00005609FBFEA2E0: <01 00 00 00  02 00 00 00  03 00 00 00>
-----------------------------------------------------------------------
```

- [Features](#features)
- [Requirements](#requirements)
- [Development environment](#development-environment)
- [Getting the library](#getting-the-library)
- [Quick start](#quick-start)
- [What is dumped](#what-is-dumped)
- [Reading the output](#reading-the-output)
- [Reference](#reference)
- [How memory is read safely](#how-memory-is-read-safely)
- [Building the project](#building-the-project)
- [Unit tests](#unit-tests)
- [Project layout](#project-layout)
- [Limitations](#limitations)
- [Version](#version)

## Features

- Header-only: `#include "memDump.h"`, no source file to compile, no library to link.
- Safe: bytes are read through the kernel (`process_vm_readv`, with a pipe as a fallback), so a
  size that is too large, a dangling pointer or a string without terminator cannot crash the
  program. Unreadable bytes are printed as `??`.
- Smart about what to dump: a pointer to an object dumps the object (its size comes from the
  type), a `char*` dumps the C string, a smart pointer dumps the object it owns, a contiguous
  container (`std::vector`, `std::string`, `std::string_view`, `std::span`) dumps its elements,
  anything else dumps its own bytes.
- Type labels (`Type std::vector<int> (3 elements) of 12 bytes`) that are the same with GCC and
  Clang. A label is only printed when it is true.
- Mistakes are compile-time errors with a readable message: a `void*`, a function pointer, a
  byte pointer, an incomplete type or a stream cannot be dumped by accident.
- Colours (on a terminal only, by default), a configurable output limit, and unformatted output
  that ignores the width, fill and base flags of the stream.
- No allocation per byte and no stream formatting per byte: a 1 MiB dump takes a few
  milliseconds.

## Requirements

| What                  | Requirement                                                                                                                                                                                           |
| --------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Operating system      | **Linux** (the CMake project refuses to configure on anything else). Kernel 3.2 or newer for `process_vm_readv`; older kernels, or a seccomp filter that forbids it, use the fallback described below |
| Compiler              | **GCC or Clang** with C++20 (the type names are taken from `__PRETTY_FUNCTION__`; any other compiler gets an `#error`). Developed with GCC 13 and Clang 18; also run with GCC 16 and Clang 23         |
| Language standard     | C++20 or newer (concepts, `std::span`, `std::bit_width`, `std::endian`, ...). C++23 and C++26 are tested too: the example and the tests are built with each, see `MEMDUMP_CXX_STANDARD`               |
| Standard library      | libstdc++ or libc++                                                                                                                                                                                   |
| Build system          | CMake 3.26 or newer, only to build the example, to run the tests or to install; using the header needs nothing                                                                                        |
| Unit tests (optional) | GoogleTest, installed or downloaded by CMake (needs `git` and network access in that case)                                                                                                            |

The header includes `<iostream>` (for `std::cout`, `std::cerr`, `std::clog`) and the POSIX
headers `<unistd.h>`, `<fcntl.h>`, `<sys/syscall.h>` and `<sys/uio.h>`.

## Development environment

The project is developed and tested on:

- Ubuntu 24.04 (Linux x86-64)
- GCC 13.3/16.2.1 and Clang 18.1/23.1.3
- CMake 3.28, 4.4.2
- GoogleTest 1.15.2 (fetched by CMake from GitHub)

Useful tools while working on it:

- **AddressSanitizer and UndefinedBehaviorSanitizer**: on by default for the example and the
  tests (`MEMDUMP_SANITIZE`). With Clang they need the `libclang-rt` development package
  (`libclang-rt-18-dev` on Ubuntu 24.04); without it the option is ignored with a warning.
- `setarch -R <program>` (turns address randomisation off) to compare the output of two builds.
- `strace` and a seccomp filter to try the fallback ways of reading memory.

The code is meant to be warning-free with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow
-Wold-style-cast`, which is what the CMake project uses for the example and the tests
(`-DMEMDUMP_WERROR=ON` turns the warnings into errors).

## Getting the library

Pick one of the following.

**Copy the header.** Put `memDump.h` anywhere in your include path and `#include "memDump.h"`.

**CMake `add_subdirectory` / `FetchContent`.** The library is the target `memDump::memDump`
(include directory and C++20). When memDump is not the top-level project only this target is
created: no example, no tests.

```cmake
add_subdirectory(path/to/memDump)          # or FetchContent_MakeAvailable(...)
target_link_libraries(myprogram PRIVATE memDump::memDump)
```

**Installed package.**

```sh
cmake -B build -DMEMDUMP_SANITIZE=OFF -DMEMDUMP_NATIVE=OFF
cmake --build build
cmake --install build --prefix /usr/local
```

```cmake
find_package(memDump 2 REQUIRED)
target_link_libraries(myprogram PRIVATE memDump::memDump)
```

The installation copies `memDump.h` to `include/`, the CMake package to `lib/cmake/memDump/`
and the example program to `bin/`.

## Quick start

```cpp
#include "memDump.h"
#include <vector>

int main() {
  int x {0x01234567};
  memDump::dumpMemory(&x);               // the int: 4 bytes, labelled "int"

  std::vector<int> v {1, 2, 3};
  memDump::dumpMemory(v);                // the 3 elements, 12 bytes

  const char* text {"Hello"};
  memDump::dumpMemory(text);             // the C string, without its terminator

  memDump::dumpMemory(&x, 12);           // 12 bytes starting at &x: only 4 are the int;
                                         // the others are read safely too
}
```

Every function takes an optional last argument, the `std::ostream` to write to
(`std::cout` by default).

## What is dumped

What `dumpMemory(x)` dumps depends on what `x` is, and only on that:

| `x` is                                                                                | The dump shows                                                                                                                                       |
| ------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| a pointer to an object (`int*`, `Foo*`, `const Foo*`)                                 | the object, `sizeof(*x)` bytes, so the size cannot be wrong. A pointer to a polymorphic base shows the base subobject: the dynamic type is not known |
| a smart pointer (`std::unique_ptr<T>`, `std::shared_ptr<T>`) to a single object       | that object, as above                                                                                                                                |
| a `char*` or `const char*` (`volatile` too)                                           | the C string, **without its terminator**. At most `setMaxDumpSize()` bytes are looked at                                                             |
| a contiguous container: `std::vector`, `std::string`, `std::string_view`, `std::span` | the elements, `data()` to `data() + size()`, not the container object. An empty container reports "zero size: nothing to dump"                       |
| an array (`int[4]`, `char[13]`, `std::array`) or any other variable or temporary      | its own bytes, `sizeof(x)` of them. A string literal is a `char` array, so its terminator is included                                                |
| `(pointer, size)`                                                                     | exactly `size` bytes at the pointer; any pointer is accepted, `void*`, functions and incomplete types included                                       |

Non-contiguous containers (`std::list`, `std::deque`, `std::map`, `std::vector<bool>`) are
dumped as the objects they are, since they have no single block of elements.

These are rejected **at compile time**, with a message that says what to do instead:

- a pointer that says nothing about the size of what it points to (`void*`, a pointer to a
  function, a `unsigned char*`, `signed char*`, `char8_t*` or `std::byte*`): use
  `dumpMemory(ptr, size)`, or `dumpMemory(&ptr)` to dump the pointer variable itself;
- a smart pointer that does not own a single complete object (an array of unknown length,
  `void`, an incomplete type);
- streams (their state is not data), `nullptr`, functions and incomplete types.

### Labels

The line `Type ... of N bytes` is printed when the label is true:

- a pointer to `T` with exactly `sizeof(T)` bytes: `Type T of N bytes`;
- a pointer to `T` with `k * sizeof(T)` bytes: `Type T (k elements) of N bytes`;
- a container: `Type std::vector<int> (3 elements) of 12 bytes` (`1 element` for one);
- a C string: `Type const char[5]`;
- any other size: no type, just `N bytes` (a label that is not true is worse than none).

Type names are normalised so that GCC and Clang print the same text (`int*`, `unsigned long`,
`std::vector<std::vector<int>>`, `(anonymous namespace)`, no `__cxx11::` or `__1::`).

## Reading the output

```
[memDump:dumpMemory]---------------------------------------------------
Type int (3 elements) of 12 bytes - Memory to dump starts at: 0x7FFF8CDE1284

                      0  1  2  3   4  5  6  7   8  9  A  B   C  D  E  F
0x00007FFF8CDE1280:              <67 45 23 01  83 12 DE 8C  FF 7F 00 00>
-----------------------------------------------------------------------
```

- The first line gives the label, the size and the address of the first byte.
- Lines are aligned to 16-byte addresses, with the offset of each column on top. A dump that
  starts in the middle of a line leaves the earlier positions blank, and ends right after the
  last byte: no byte outside the requested range is ever shown.
- The dumped bytes are enclosed in `<` and `>`; bytes are grouped by four.
- `??` is a byte that could not be read.
- Notes follow the dump when they apply: `output truncated: N of M bytes shown (the limit is
  set by setMaxDumpSize)`, or `memory cannot be probed here: the bytes were read unchecked`.
- When there is nothing to dump a one-line message is printed instead, and the function returns
  `false`: `null pointer`, `zero size`, `null C string`, `empty C string`, `C string not
  readable`, or `the range goes past the end of the address space`.

With colours on, the data is red and the `??` marks are yellow.

## Reference

Everything is in the namespace `memDump`. The `dumpMemory()` functions return `true` when a
dump was written (even if some bytes show as `??`) and `false` when there was nothing to dump
or when the stream failed.

### Dumping

```cpp
bool dumpMemory(const void* ptr, std::size_t size,
                std::string_view label = "", std::ostream& os = defaultStream());
template <typename T> bool dumpMemory(T* ptr, std::size_t size, std::ostream& os = ...);
template <typename X> bool dumpMemory(X&& x, std::ostream& os = defaultStream());
```

The first form dumps `size` bytes at `ptr` with the label you give. The second computes the
label from `T` (see [Labels](#labels)). The third picks what to dump from the type of `x`, as
described in [What is dumped](#what-is-dumped).

### Settings

| Function               | Purpose                                                                                                                                                                                     |
| ---------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `setMaxDumpSize(n)`    | The most bytes one call shows (and, for a C string, looks at). A bigger dump is cut and says so. Default `defaultMaxDumpSize`, 1 MiB. A value of 0 is taken as 1. Returns the size in use   |
| `setColorMode(mode)`   | `ColorMode::Auto` (default), `Always` or `Never`. Returns the mode in use                                                                                                                   |
| `useColor(os)`         | Whether a dump written to `os` would have colours with the current mode. Use it to colour your own output the same way (`FGGREEN`, `FGRED`, `FGYELLOW` and `RESET_COLOR` are plain strings) |
| `resetMemoryProbing()` | Forget which ways of reading memory failed, and try them all again from the first                                                                                                           |
| `checkEndianness(os)`  | Prints `little-endian`, `big-endian` or `mixed-endian`                                                                                                                                      |
| `versionInfo()`        | `"memDump: Version 2.0.0"`                                                                                                                                                                  |
| `defaultStream()`      | `std::cout`                                                                                                                                                                                 |

All settings are global to the program and **not thread-safe**: set them before starting
threads, and do not dump from several threads to the same stream at the same time.

### Colours

- **Auto**: colours only when the stream is `std::cout`, `std::cerr` or `std::clog`, is a
  terminal, and the environment allows it (`NO_COLOR` unset or empty, `TERM` not `dumb`). A
  file, a pipe or any other stream gets plain text. A standard stream whose buffer was replaced
  (`std::cout.rdbuf(other)`) is no longer the terminal and gets plain text; use `Always` if the
  replacement is one, and after `std::ios::sync_with_stdio(false)`.
- The environment and the terminal are looked at by the first dump to `cout` and to
  `cerr`/`clog`, not by every one. `setColorMode()` (even with `Auto`) makes it look again.
- **Always** and **Never** are unconditional.

### Output and the stream

The text of a dump is formatted by hand and written with unformatted writes only, so the
width, fill, base and other flags of your stream do not affect it, and are not changed. The
stream is flushed at the end of every dump, so the output is there even if the program crashes
right after.

## How memory is read safely

A plain load from a wrong address would crash the program (or be flagged by a sanitizer), so
the bytes are copied by the kernel, which reports failure instead:

1. **`process_vm_readv()`** on the current process.
2. If the call does not exist or is forbidden (`ENOSYS`, `EPERM`, `EACCES`: an old kernel, or a
   seccomp filter as in many containers), the memory is **written to a pipe** with the `write`
   system call, which fails with `EFAULT` the same way, and read back.
3. If even that is not possible, the bytes are **read directly**. This can crash on a wrong
   size, and every dump says so (`memory cannot be probed here: the bytes were read
   unchecked`). Running out of file descriptors only affects the dump that was running.

Memory is copied in chunks that never leave an aligned 4 KiB block, so a chunk is either
entirely readable or not at all; only the bytes that can be asked for are copied (a one-byte
object costs one byte). A way of reading that does not work is not tried again by the next
dumps, until `resetMemoryProbing()`.

A C string is measured with the same reader, so a string without terminator stops at the end of
readable memory (or at `setMaxDumpSize()` bytes) instead of running off.

Kernel-copy reads are invisible to AddressSanitizer: a wrong size over a valid-looking heap
region will not be reported by it, but it cannot crash the program either.

## Building the project

The library needs no build. What is built here is the **example program** and, on request, the
**unit tests**.

```sh
cmake -B build                 # configure (Debug, sanitizers on)
cmake --build build            # build the example
./build/example/mem-dump-example
```

### CMake options

All options are given as `-D<NAME>=ON|OFF`.

| Option                  | Default           | Meaning                                                                                                                                     |
| ----------------------- | ----------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| `MEMDUMP_BUILD_EXAMPLE` | ON when top-level | Build `example/`                                                                                                                            |
| `MEMDUMP_BUILD_TESTS`   | OFF               | Build `tests/` and register them with CTest (needs GoogleTest)                                                                              |
| `MEMDUMP_FETCH_GTEST`   | ON                | Download GoogleTest when it is not installed (an option of `tests/`)                                                                        |
| `MEMDUMP_WERROR`        | OFF               | Treat compiler warnings as errors (example and tests)                                                                                       |
| `MEMDUMP_NATIVE`        | ON                | Add `-march=native` (not portable)                                                                                                          |
| `MEMDUMP_SANITIZE`      | ON                | Build with AddressSanitizer and UndefinedBehaviorSanitizer                                                                                  |
| `MEMDUMP_VERBOSE`       | ON                | Print the full compiler command lines                                                                                                       |
| `MEMDUMP_CXX_STANDARD`  | 20                | `20`, `23` or `26`: the standard of the example and the tests (the library only needs C++20; a project that uses it picks its own standard) |

An optional flag is tested with the compiler first; one that is not supported is ignored with a
warning. For single-configuration generators the build type defaults to Debug.

Examples:

```sh
# another compiler
cmake -B build -DCMAKE_CXX_COMPILER=clang++
CXX=clang++ cmake -B build

# a release build without sanitizers
cmake -B build -DCMAKE_BUILD_TYPE=Release -DMEMDUMP_SANITIZE=OFF

# the example and the tests as C++23 or C++26
cmake -B build -DMEMDUMP_CXX_STANDARD=23
cmake -B build -DMEMDUMP_CXX_STANDARD=26

# a debug build with sanitizers and warnings as errors
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DMEMDUMP_SANITIZE=ON -DMEMDUMP_WERROR=ON
```

When nothing says otherwise, `g++` is looked up in the `PATH` and used. `-DCMAKE_CXX_COMPILER`,
the `CXX` environment variable and toolchain files take precedence.

### Install and packaging

```sh
cmake --install build --prefix /usr/local     # header, CMake package, example program
cpack --config build/CPackConfig.cmake        # a package (from the top-level project)
```

A binary built with sanitizers needs the sanitizer runtimes of the build machine, and one built
with `-march=native` may not run elsewhere, so **installing or packaging a sanitised build
fails** (and a native build prints a warning). Reconfigure with `-DMEMDUMP_SANITIZE=OFF`
`-DMEMDUMP_NATIVE=OFF`, or with `-DMEMDUMP_BUILD_EXAMPLE=OFF` to install only the library.

### The example

`example/example.cpp` shows 23 cases: pointers to heap and stack objects, placement `new`,
`std::shared_ptr`, arrays, global storage, scalars, strings and `std::string`, a type with an
overloaded `operator&`, and a wrong size (`dumpMemory(&d, 500)`, which does not crash). Run it
and read the output next to the source.

## Unit tests

The tests are written with GoogleTest: about 300 test cases, plus 20 checks of code that must
not compile, all registered with CTest.

```sh
cmake -B build -DMEMDUMP_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure   # or ./build/tests/memDump-tests
```

- GoogleTest is taken from the system if `find_package(GTest)` finds it, and otherwise fetched
  at v1.15.2 (pinned by commit). `-DMEMDUMP_FETCH_GTEST=OFF` forbids the download.
- The tests are one executable, `memDump-tests`; every `TEST()` is a CTest test of its own
  (`gtest_discover_tests`, with a timeout). `memDump-static-lifetime` is a small helper program
  that the lifetime tests run.
- The sanitizers (`MEMDUMP_SANITIZE`, on by default) and the warnings apply to the tests too;
  run them with `-DMEMDUMP_WERROR=ON` in CI. The suite passes with GCC 13 (Debug with ASan and
  UBSan, Release with `-Werror`) and with Clang 18, each as C++20 and as C++23, and the example
  and the tests were also run with GCC 16.2 and Clang 23.1, as C++20, C++23 and C++26
  (`-DMEMDUMP_CXX_STANDARD=23` or `26`). The library keeps C++20 as its minimum: building the
  tests as C++23 or C++26 checks that it also works for the projects that use a newer standard.
  A CI job should run every combination of compiler and standard it can.
- C++26 needs a compiler and a CMake that know it. With a CMake that does not know C++26 for
  the compiler in use, the project passes `-std=c++2c` itself (and says so); with a compiler
  that does not accept it (GCC 13, for instance), configuration stops with a message.
- The compile-fail checks run the compiler with `-fdiagnostics-plain-output` when it has that
  option (GCC 16 nests and indents the diagnostics of templates by default).

### What is tested

| File                | Subject                                                                                                                                                                                                                                                     |
| ------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `test_settings.cpp` | version macros, layout constants, colour codes, `setMaxDumpSize` and `setColorMode`, endianness check, `errno` preserved, no leaked file descriptors, independence from the formatting state of the stream                                                  |
| `test_names.cpp`    | type-name table and `normalizeTypeName()` (templates, `> >`, arrays, function types, anonymous namespaces, very long names) and its helpers                                                                                                                 |
| `test_sink.cpp`     | the output buffer: flush thresholds, hexadecimal formatting, failing streams, exceptions                                                                                                                                                                    |
| `test_reader.cpp`   | safe reading in each mode (`process_vm_readv`, pipe, unchecked): guard pages, the top of the address space, interrupted calls, fallback under a seccomp filter, file-descriptor exhaustion                                                                  |
| `test_dump.cpp`     | the exact text of a dump for every offset and size against an independent reference formatter, labels, "nothing to dump", the size limit, unreadable memory, random layouts and random wild pointers                                                        |
| `test_cstring.cpp`  | C strings: every alignment and length, page boundaries, the limit, all read modes, a random comparison with a naive scan                                                                                                                                    |
| `test_dispatch.cpp` | what each kind of argument dumps (pointers, `char*`, smart pointers, containers, values, `(pointer, size)`), the concepts, return values                                                                                                                    |
| `test_color.cpp`    | automatic colour (`NO_COLOR`, `TERM`, a pseudo-terminal, replaced stream buffers, caching) and coloured dumps                                                                                                                                               |
| `test_odr.cpp`      | the same type complete in one translation unit and incomplete in another (`odr_*.cpp`)                                                                                                                                                                      |
| `test_lifetime.cpp` | dumps from static constructors and destructors (`helpers/static_lifetime.cpp`)                                                                                                                                                                              |
| `compile_fail/`     | code that must be refused with a clear `static_assert` message (`void*`, function pointers, `unsigned char*`, `std::byte*`, incomplete types, `unique_ptr<T[]>`, streams, `nullptr`...), and one case that must compile; run by CTest through `check.cmake` |

### Tests and child processes

What cannot be undone, or may kill the process, runs in a forked child (`runInChild` in
`tests/support.h`): a seccomp filter that denies `process_vm_readv` or writes to a pipe, a low
`RLIMIT_NOFILE`, a pseudo-terminal. A test whose child cannot set up its filter or limit is
skipped, not failed. Tests of the unchecked read mode never dump unreadable memory: it would
crash, which is what that mode means.

### Writing a test

- Use `StateFixture` (`tests/support.h`): every test starts from the default size limit, no
  colours and the best way of reading, and the global state is restored afterwards.
- Dump into a `std::ostringstream`; `ColorMode::Always` and `Never` make the output independent
  of the terminal.
- `Mapping` gives memory with known readable and unreadable pages (and a guard page after the
  last one); `reference()` builds the expected text of a dump independently of the library.
- Where a group or a line ends depends on the alignment of the data: use `showsBytes()` or
  `tokensOf()` instead of looking for a group of bytes in the text.
- The pieces of the implementation are in `memDump::detail` and can be called directly.
- Add the file to `tests/CMakeLists.txt`.

## Project layout

```
memDump.h                      the whole library
CMakeLists.txt                 library target, options, install and packaging
cmake/memDumpConfig.cmake.in   template of the installed CMake package
example/
  CMakeLists.txt               builds mem-dump-example
  example.cpp                  the examples of dumps
tests/
  CMakeLists.txt               GoogleTest, the test executable, the compile-fail cases
  support.h, support.cpp       fixture, memory with a known layout, reference formatter, runInChild
  test_*.cpp                   the unit tests (see "What is tested")
  odr.h, odr_*.cpp             a type complete in one file and incomplete in another
  memDump_header_only.cpp      a further file that includes the header (ODR check at link time)
  helpers/static_lifetime.cpp  program that dumps from static constructors and destructors
  compile_fail/                cases.cpp and check.cmake: code that must not compile
```

Everything in `memDump::detail` is an implementation detail and may change; the public
interface is what is described in the [Reference](#reference).

## Limitations

- Linux only, GCC or Clang only.
- Not thread-safe by design: the settings are global, and the dump functions do not lock the
  stream.
- Memory that is readable but special can still print `??`: for instance a mapping such as
  `[vvar]` refuses `process_vm_readv`. A transient `ENOMEM` or `EAGAIN` from the kernel also
  shows as `??` for that chunk.
- Sanitizers cannot see a wrong size, because the kernel does the copy.
- A seccomp filter that kills the process (`SECCOMP_RET_KILL`, `SIGSYS`) instead of returning
  an error for `process_vm_readv` or `write` cannot be handled.
- Type names come from the compiler: what GCC and Clang spell differently and cannot be made
  equal (default template arguments GCC may show and Clang does not, lambdas) stays as it is.
- The dump is limited to `setMaxDumpSize()` bytes (1 MiB by default) per call.
- The type name of a `T` is built once and kept for the whole run (a few bytes per type).

## Version

The version is defined in `memDump.h` as `MEMDUMP_VERSION_MAJOR`, `MEMDUMP_VERSION_MINOR` and
`MEMDUMP_VERSION_PATCH` (and `MEMDUMP_VERSION`, the string `"2.0.0"`). It is the only place to
change: `CMakeLists.txt` reads the three numbers from the header, and `memDump::versionInfo()`
returns the string. The CMake package uses semantic-version compatibility
(`SameMajorVersion`).
