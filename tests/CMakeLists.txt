# Unit tests (GoogleTest)
#
# GoogleTest is taken from the system when it is installed (find_package), and downloaded
# otherwise, at the version below. Use -DMEMDUMP_FETCH_GTEST=OFF to forbid the download (the
# configuration then fails if GoogleTest is not installed)
option(MEMDUMP_FETCH_GTEST "Download GoogleTest when it is not installed" ON)

find_package(GTest)
if(NOT GTest_FOUND)
  if(NOT MEMDUMP_FETCH_GTEST)
    message(FATAL_ERROR "MEMDUMP_BUILD_TESTS=ON needs GoogleTest: install it, or allow the download with -DMEMDUMP_FETCH_GTEST=ON")
  endif()
  include(FetchContent)
  # v1.15.2, pinned by its commit
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        b514bdc898e2951020cbdca1304b75f5950d1f59
    GIT_SHALLOW    OFF)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

include(GoogleTest)

# One executable for all the tests. Every .cpp file of it includes memDump.h: the library is
# header-only, so linking several of them also checks that nothing in the header is defined
# twice (the ODR), as it is in any program that includes it from more than one file
add_executable(memDump-tests
  support.cpp
  test_settings.cpp
  test_names.cpp
  test_sink.cpp
  test_reader.cpp
  test_dump.cpp
  test_cstring.cpp
  test_dispatch.cpp
  test_color.cpp
  test_odr.cpp
  test_lifetime.cpp
  odr_incomplete.cpp
  odr_complete.cpp
  memDump_header_only.cpp
)
target_link_libraries(memDump-tests PRIVATE memDump::memDump memDump-build-options GTest::gtest_main)
target_include_directories(memDump-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(memDump-tests PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(memDump-tests PRIVATE MEMDUMP_TEST_CXX_STANDARD=${MEMDUMP_CXX_STANDARD})

# A program that dumps from static constructors and destructors; test_lifetime.cpp runs it
add_executable(memDump-static-lifetime helpers/static_lifetime.cpp)
target_link_libraries(memDump-static-lifetime PRIVATE memDump::memDump memDump-build-options)
set_target_properties(memDump-static-lifetime PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(memDump-tests PRIVATE
  MEMDUMP_TEST_LIFETIME_HELPER="$<TARGET_FILE:memDump-static-lifetime>")
add_dependencies(memDump-tests memDump-static-lifetime)

# Every TEST() becomes a CTest test of its own
gtest_discover_tests(memDump-tests
  DISCOVERY_MODE PRE_TEST
  PROPERTIES TIMEOUT 120)

# Code that must not compile: each case of compile_fail/cases.cpp is refused, with a message
# that says what to do. Case 0 is the same file without the forbidden lines: it must compile
set(MEMDUMP_CF_DIR ${CMAKE_CURRENT_SOURCE_DIR}/compile_fail)
set(MEMDUMP_CF_INC $<TARGET_PROPERTY:memDump::memDump,INTERFACE_INCLUDE_DIRECTORIES>)
function(memdump_compile_fail case regex)
  add_test(NAME compile_fail.${case}
    COMMAND ${CMAKE_COMMAND} -DCXX=${CMAKE_CXX_COMPILER} -DSTD=${MEMDUMP_CXX_STANDARD} -DSOURCE=${MEMDUMP_CF_DIR}/cases.cpp
            "-DINCLUDE=${MEMDUMP_CF_INC}" -DCASE=${case} "-DREGEX=${regex}"
            -P ${MEMDUMP_CF_DIR}/check.cmake)
endfunction()
memdump_compile_fail(0 ".*")
foreach(case 1 2 3 4 5 6 7 8 18 19)  # pointers to what has no known size
  memdump_compile_fail(${case} "the size of what ptr points to is not known")
endforeach()
foreach(case 9 10 11 16 17)          # streams, nullptr, functions
  memdump_compile_fail(${case} "cannot be dumped")
endforeach()
foreach(case 12 13 14 15)            # smart pointers that do not own one complete object
  memdump_compile_fail(${case} "smart pointer.*must own a single complete object")
endforeach()
