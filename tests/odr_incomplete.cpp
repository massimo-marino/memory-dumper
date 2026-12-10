//
// odr_incomplete.cpp: here Opaque is an incomplete type
//
#include "memDump.h"
#include "odr.h"
#include <sstream>

struct Opaque;

std::string dumpOpaqueWhereItIsIncomplete(const void* p, std::size_t size) {
  std::ostringstream os;
  memDump::dumpMemory(static_cast<const Opaque*>(p), size, os);
  return os.str();
}
