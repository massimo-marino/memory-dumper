//
// static_lifetime.cpp
//
// A program that dumps before main() and after it: from the constructor and from the
// destructor of static objects, with types whose names are built for the first time in each of
// those places. Run by the tests (test_lifetime.cpp), which look at what it prints
//
#include "memDump.h"
#include <iostream>
#include <string>
#include <vector>

namespace {
struct OnlyBeforeMain { int v {1}; };
struct OnlyInDestructor { int v {2}; };
struct InBoth { int v {3}; };

struct BeforeMain {
  BeforeMain() {
    std::cout << "BEFORE-MAIN\n";
    OnlyBeforeMain a;
    InBoth b;
    memDump::dumpMemory(&a);
    memDump::dumpMemory(&b);
    memDump::dumpMemory(std::string{"early"});
    std::cout << "colour=" << memDump::useColor(std::cout) << "\n";
  }
} beforeMain;

struct AtExit {
  ~AtExit() {
    std::cout << "AT-EXIT\n";
    OnlyInDestructor a;
    InBoth b;
    memDump::dumpMemory(&a);
    memDump::dumpMemory(&b);
    memDump::dumpMemory(std::vector<int>{4, 5});
    memDump::dumpMemory("late");
  }
} atExit;  // the last one made is the first one destroyed: it runs before the objects above
}  // namespace

int main() {
  std::cout << "IN-MAIN\n";
  int x {9};
  memDump::dumpMemory(&x);
  return 0;
}
