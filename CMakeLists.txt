cmake_minimum_required(VERSION 3.26)

# Default compiler: g++, used only when nothing else was requested, so
# -DCMAKE_CXX_COMPILER=..., the CXX environment variable and toolchain files still win.
# g++ is looked up in PATH and stored with its full path; if it isn't installed, CMake's
# own compiler detection is left alone instead of failing on a hard-coded name.
# This must come before project(), and only matters when memDump is the top-level project.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND
   NOT DEFINED CMAKE_CXX_COMPILER AND NOT DEFINED ENV{CXX})
  find_program(MEMDUMP_DEFAULT_CXX NAMES g++ NO_CACHE)
  if(MEMDUMP_DEFAULT_CXX)
    set(CMAKE_CXX_COMPILER "${MEMDUMP_DEFAULT_CXX}")
  endif()
endif()

# The version of the project is the version of the library, which memDump.h defines: it is
# read from there, so that there is only one place to change
file(STRINGS memDump.h memdumpVersionLines REGEX "^#define MEMDUMP_VERSION_(MAJOR|MINOR|PATCH) [0-9]+$")
foreach(part MAJOR MINOR PATCH)
  if(memdumpVersionLines MATCHES "MEMDUMP_VERSION_${part} ([0-9]+)")
    set(memdumpVersion${part} ${CMAKE_MATCH_1})
  else()
    message(FATAL_ERROR "memDump.h: no '#define MEMDUMP_VERSION_${part} <number>' line found")
  endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS memDump.h)  # a new version reconfigures

project(memDump
  VERSION ${memdumpVersionMAJOR}.${memdumpVersionMINOR}.${memdumpVersionPATCH}
  DESCRIPTION "memDump: memory dumper for Linux"
  LANGUAGES CXX)

# memDump is developed and tested on Linux only
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "memDump supports Linux only (found: ${CMAKE_SYSTEM_NAME})")
endif()

# memDump is a header-only library (memDump.h). What is built here is the example and, on
# request, the unit tests; both are only built when memDump is the top-level project, unless
# asked for, so that a project that includes memDump with add_subdirectory() or FetchContent
# gets just the library target memDump::memDump
#
# Options (all can be given with -D<NAME>=ON/OFF on the command line)
option(MEMDUMP_BUILD_EXAMPLE "Build the example program (example/)"                      ${PROJECT_IS_TOP_LEVEL})
option(MEMDUMP_BUILD_TESTS   "Build the unit tests (tests/); they need GoogleTest"        ON)
option(MEMDUMP_WERROR        "Treat compiler warnings as errors (example and tests)"      OFF)
option(MEMDUMP_NATIVE        "Optimize for this machine (-march=native); not portable"    ON)
option(MEMDUMP_SANITIZE      "Build with AddressSanitizer and UndefinedBehaviorSanitizer" ON)
option(MEMDUMP_VERBOSE       "Print the full compiler command lines while building"       ON)
# The language standard of what is built here (the example and the tests). The library itself
# needs C++20 and nothing more: 23 and 26 check that it also works when its users are on a newer
# standard
set(MEMDUMP_CXX_STANDARD "20" CACHE STRING "C++ standard of the example and the tests: 20, 23 or 26")
set_property(CACHE MEMDUMP_CXX_STANDARD PROPERTY STRINGS 20 23 26)
if(NOT MEMDUMP_CXX_STANDARD MATCHES "^(20|23|26)$")
  message(FATAL_ERROR "MEMDUMP_CXX_STANDARD must be 20, 23 or 26, not '${MEMDUMP_CXX_STANDARD}'")
endif()

# To use another compiler:
#   cmake -B build -DCMAKE_CXX_COMPILER=clang++
#   CXX=clang++ cmake -B build
# To get a debugging build with sanitizers:
#   cmake -B build -DCMAKE_BUILD_TYPE=Debug -DMEMDUMP_SANITIZE=ON
# To get a release build without sanitizers:
#   cmake -B build -DCMAKE_BUILD_TYPE=Release -DMEMDUMP_SANITIZE=OFF
# To build the example and the tests as C++23 or C++26 (the library is C++20 or newer):
#   cmake -B build -DMEMDUMP_CXX_STANDARD=23
#   cmake -B build -DMEMDUMP_CXX_STANDARD=26
# To build and run the unit tests:
#   cmake -B build -DMEMDUMP_BUILD_TESTS=ON && cmake --build build && ctest --test-dir build

if(PROJECT_IS_TOP_LEVEL)
  # Default to Debug for single-config generators when nothing was requested
  get_property(isMultiConfig GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
  if(NOT isMultiConfig AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
  endif()

  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
  set(CMAKE_VERBOSE_MAKEFILE ${MEMDUMP_VERBOSE})
endif()

include(CheckCXXCompilerFlag)
include(GNUInstallDirs)

################################################################################
# The library: header only. Whoever links memDump::memDump gets the include directory and C++20
add_library(memDump INTERFACE)
add_library(memDump::memDump ALIAS memDump)
target_include_directories(memDump INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(memDump INTERFACE cxx_std_20)

################################################################################
# Warnings and optional flags for what is built in this project (the example and the tests),
# not for the users of the library. Every optional flag is tested with the compiler in use
# before it is requested
set(memdumpCompileFlags "")
set(memdumpLinkFlags "")
set(memdumpNativeApplied OFF)     # set only when the flag is really used
set(memdumpSanitizeApplied OFF)   # set only when the flags are really used

if(MEMDUMP_NATIVE)
  check_cxx_compiler_flag(-march=native MEMDUMP_HAS_MARCH_NATIVE)
  if(MEMDUMP_HAS_MARCH_NATIVE)
    list(APPEND memdumpCompileFlags -march=native)
    set(memdumpNativeApplied ON)
  else()
    message(WARNING "MEMDUMP_NATIVE=ON, but ${CMAKE_CXX_COMPILER_ID} does not support -march=native: ignored")
  endif()
endif()

if(MEMDUMP_SANITIZE)
  # The flag must be given at link time too, or the check would fail at the link step
  set(CMAKE_REQUIRED_LINK_OPTIONS -fsanitize=address,undefined)
  check_cxx_compiler_flag(-fsanitize=address,undefined MEMDUMP_HAS_SANITIZERS)
  unset(CMAKE_REQUIRED_LINK_OPTIONS)
  if(MEMDUMP_HAS_SANITIZERS)
    # -g so that reports have file names and line numbers even in a Release build
    list(APPEND memdumpCompileFlags -fsanitize=address,undefined -fno-omit-frame-pointer -g)
    list(APPEND memdumpLinkFlags -fsanitize=address,undefined)
    set(memdumpSanitizeApplied ON)
  else()
    message(WARNING "MEMDUMP_SANITIZE=ON, but ${CMAKE_CXX_COMPILER_ID} cannot build with ASan/UBSan: ignored")
  endif()
endif()

# One target that carries all of it: the example and the tests link it
add_library(memDump-build-options INTERFACE)
target_compile_options(memDump-build-options INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wold-style-cast
  $<$<BOOL:${MEMDUMP_WERROR}>:-Werror>
  ${memdumpCompileFlags})
target_link_options(memDump-build-options INTERFACE ${memdumpLinkFlags})
# The standard asked for. A CMake or a compiler that does not know the feature (C++26 needs a
# recent CMake and a compiler that has it: GCC 14 or newer, Clang 17 or newer) is not an error as
# long as the compiler itself accepts the flag: the flag is given directly, as -std=c++2c
if("cxx_std_${MEMDUMP_CXX_STANDARD}" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
  target_compile_features(memDump-build-options INTERFACE cxx_std_${MEMDUMP_CXX_STANDARD})
elseif(MEMDUMP_CXX_STANDARD EQUAL 26)
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag(-std=c++2c memdumpHasStdCxx2c)
  if(NOT memdumpHasStdCxx2c)
    message(FATAL_ERROR "MEMDUMP_CXX_STANDARD=26: this compiler (${CMAKE_CXX_COMPILER_ID} "
                        "${CMAKE_CXX_COMPILER_VERSION}) does not accept -std=c++2c")
  endif()
  message(STATUS "memDump: this CMake does not know C++26 for this compiler: using -std=c++2c")
  target_compile_features(memDump-build-options INTERFACE cxx_std_23)
  target_compile_options(memDump-build-options INTERFACE -std=c++2c)
else()
  message(FATAL_ERROR "MEMDUMP_CXX_STANDARD=${MEMDUMP_CXX_STANDARD}: this compiler does not support it")
endif()

################################################################################
if(MEMDUMP_BUILD_EXAMPLE)
  add_subdirectory(example)
endif()

if(MEMDUMP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

################################################################################
# Install and packaging (the project VERSION and DESCRIPTION feed CPack): the header, and
# the CMake package that lets other projects use find_package(memDump) and link memDump::memDump
include(CMakePackageConfigHelpers)

install(FILES memDump.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS memDump EXPORT memDumpTargets)
install(EXPORT memDumpTargets
  NAMESPACE memDump::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/memDump)

configure_package_config_file(cmake/memDumpConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/memDumpConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/memDump)
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/memDumpConfigVersion.cmake
  COMPATIBILITY SameMajorVersion
  ARCH_INDEPENDENT)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/memDumpConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/memDumpConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/memDump)

if(PROJECT_IS_TOP_LEVEL)
  include(CPack)
endif()
