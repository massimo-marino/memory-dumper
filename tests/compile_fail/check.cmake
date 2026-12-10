# Compiles tests/compile_fail/cases.cpp with -DCASE=<CASE> and checks that the compiler refuses
# it, with the message REGEX, and with one error about a static assertion (one message, not a
# cascade). With CASE 0 the file must compile
#   cmake -DCXX=<compiler> -DSOURCE=<file> -DSTD=<20|23|26> -DINCLUDE=<dir> -DCASE=<n> [-DREGEX=<regex>] -P check.cmake
# GCC 16 nests and indents the diagnostics of templates; the plain format is what is checked here.
# A compiler that does not have the option (older GCC, Clang) is simply run without it
execute_process(COMMAND ${CXX} -fdiagnostics-plain-output -fsyntax-only -x c++ /dev/null
  RESULT_VARIABLE plainResult OUTPUT_QUIET ERROR_QUIET)
if(plainResult EQUAL 0)
  set(plainOutput -fdiagnostics-plain-output)
else()
  set(plainOutput "")
endif()

execute_process(
  COMMAND ${CXX} -std=c++${STD} ${plainOutput} -fsyntax-only -DCASE=${CASE} -I${INCLUDE} ${SOURCE}
  RESULT_VARIABLE result
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err)
set(text "${out}${err}")

if(CASE EQUAL 0)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "CASE 0 must compile, and does not:\n${text}")
  endif()
  return()
endif()

if(result EQUAL 0)
  message(FATAL_ERROR "CASE ${CASE} compiled, and it must not")
endif()
if(NOT text MATCHES "${REGEX}")
  message(FATAL_ERROR "CASE ${CASE}: the message does not match '${REGEX}':\n${text}")
endif()
string(REGEX MATCHALL "static assertion failed" assertions "${text}")
list(LENGTH assertions count)
if(NOT count EQUAL 1)
  message(FATAL_ERROR "CASE ${CASE}: ${count} failed static assertions, one expected:\n${text}")
endif()
string(REGEX MATCHALL "error:" errors "${text}")
list(LENGTH errors errorCount)
if(errorCount GREATER 2)
  message(FATAL_ERROR "CASE ${CASE}: ${errorCount} errors, a cascade:\n${text}")
endif()
