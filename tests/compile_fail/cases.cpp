//
// cases.cpp
//
// Programs that must not compile, each with a message that says what to do instead. CASE picks
// one; CASE 0 is the same file with only what is allowed, and must compile (tests/CMakeLists.txt)
//
#include "memDump.h"
#include <cstddef>
#include <memory>
#include <sstream>

struct Incomplete;
void function() {}
struct Fancy {
  int* p {nullptr};
  Fancy() = default;
  Fancy(std::nullptr_t) {}
  Fancy(int* q) : p {q} {}
  explicit operator bool() const { return p != nullptr; }
  int& operator*() const { return *p; }
  int* operator->() const { return p; }
  bool operator==(const Fancy&) const = default;
};
struct FancyDeleter {
  using pointer = Fancy;
  void operator()(Fancy) const {}
};

int main() {
  std::ostringstream os;
  int x {0};
  int* ip {&x};
  void* vp {&x};
  const void* cvp {&x};
  unsigned char* ucp {nullptr};
  signed char* scp {nullptr};
  std::byte* bp {nullptr};
  char8_t* c8p {nullptr};
  void (*fp)() {&function};
  Incomplete* incompletePointer {nullptr};
  std::shared_ptr<void> sharedVoid;
  std::unique_ptr<int[]> uniqueArray;
  std::shared_ptr<Incomplete> sharedIncomplete;
  std::unique_ptr<int, FancyDeleter> fancy;
  (void)ip; (void)vp; (void)cvp; (void)ucp; (void)scp; (void)bp; (void)c8p; (void)fp;
  (void)incompletePointer; (void)sharedVoid; (void)uniqueArray; (void)sharedIncomplete; (void)fancy;

#if CASE == 0
  memDump::dumpMemory(ip, os);
  memDump::dumpMemory(vp, 4, os);
  memDump::dumpMemory(cvp, 4, os);
  memDump::dumpMemory(ucp, 4, os);
  memDump::dumpMemory(bp, 4, os);
  memDump::dumpMemory(fp, 4, os);
  memDump::dumpMemory(incompletePointer, 4, os);
  memDump::dumpMemory(&vp, os);
  memDump::dumpMemory(&ucp, os);
  memDump::dumpMemory(x, os);
  memDump::dumpMemory(std::make_unique<int>(1), os);
  memDump::dumpMemory(std::make_shared<int>(1), os);
#elif CASE == 1
  memDump::dumpMemory(vp, os);
#elif CASE == 2
  memDump::dumpMemory(cvp, os);
#elif CASE == 3
  memDump::dumpMemory(fp, os);
#elif CASE == 4
  memDump::dumpMemory(ucp, os);
#elif CASE == 5
  memDump::dumpMemory(bp, os);
#elif CASE == 6
  memDump::dumpMemory(scp, os);
#elif CASE == 7
  memDump::dumpMemory(c8p, os);
#elif CASE == 8
  memDump::dumpMemory(incompletePointer, os);
#elif CASE == 9
  memDump::dumpMemory(os, os);
#elif CASE == 10
  memDump::dumpMemory(nullptr, os);
#elif CASE == 11
  memDump::dumpMemory(function, os);
#elif CASE == 12
  memDump::dumpMemory(sharedVoid, os);
#elif CASE == 13
  memDump::dumpMemory(uniqueArray, os);
#elif CASE == 14
  memDump::dumpMemory(sharedIncomplete, os);
#elif CASE == 15
  memDump::dumpMemory(fancy, os);
#elif CASE == 16
  memDump::dumpMemory(std::cout);
#elif CASE == 17
  memDump::dumpMemory(static_cast<const std::ios_base&>(os), os);
#elif CASE == 18
  memDump::dumpMemory(static_cast<void* const>(vp), os);
#elif CASE == 19
  memDump::dumpMemory(&function, os);
#endif
}
