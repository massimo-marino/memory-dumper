//
// odr.h
//
// Two translation units that see the same type in two ways: incomplete in one, complete in the
// other. The functions of the library that depend on it must not be merged by the linker
//
#pragma once
#include <cstddef>
#include <string>

std::string dumpOpaqueWhereItIsIncomplete(const void* p, std::size_t size);
std::string dumpOpaqueWhereItIsComplete(const void* p, std::size_t size);
