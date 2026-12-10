//
// odr_complete.cpp: here Opaque is a complete type, of 8 bytes
//
#include "memDump.h"
#include "odr.h"
#include <sstream>

struct Opaque {
  int a;
  int b;
};

std::string dumpOpaqueWhereItIsComplete(const void* p, std::size_t size) {
  std::ostringstream os;
  memDump::dumpMemory(static_cast<const Opaque*>(p), size, os);
  return os.str();
}
