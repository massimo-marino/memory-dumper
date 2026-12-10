//
// memDump_header_only.cpp
//
// Nothing but the header: a second translation unit of the test program (see
// tests/CMakeLists.txt). The library is header-only, so a definition in memDump.h that is not
// inline or a template makes the link of memDump-tests fail with a "multiple definition" error,
// as it would in any program that includes the header from more than one file
//
#include "memDump.h"
