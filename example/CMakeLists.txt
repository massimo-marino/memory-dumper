# The example program: it uses memDump the way any other project does, by linking the library
# target. The warnings and the optional flags (sanitizers, -march=native) come from the top-level
# CMakeLists.txt
add_executable(mem-dump-example example.cpp)

target_link_libraries(mem-dump-example PRIVATE memDump::memDump memDump-build-options)
set_target_properties(mem-dump-example PROPERTIES CXX_EXTENSIONS OFF)

# A sanitised binary needs the sanitizer runtimes of the build machine, and -march=native
# code may not run elsewhere, so they are not installed or packaged by accident.
# install(CODE) is also executed by "cpack", so both commands are covered.
if(memdumpSanitizeApplied)
  install(CODE [[message(FATAL_ERROR
    "memDump was built with ASan/UBSan: reconfigure with -DMEMDUMP_SANITIZE=OFF to install or package it")]])
endif()
if(memdumpNativeApplied)
  install(CODE [[message(WARNING
    "memDump was built with -march=native: it may not run on other machines (use -DMEMDUMP_NATIVE=OFF)")]])
endif()
install(TARGETS mem-dump-example RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
