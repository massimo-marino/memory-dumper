//
// example.cpp
//
// Examples of memory dumps
//
#include "memDump.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <source_location>

using namespace std::string_literals;
////////////////////////////////////////////////////////////////////////////////
// 14 data bytes + 10 bytes of padding = 24 bytes
class PaddedClass {
public:
  char a;     // 1 byte
              // 3 bytes of padding inserted here
  int32_t b;  // 4 bytes (requires 4-byte alignment)
  char c;     // 1 byte
              // 7 bytes of padding inserted here
  double d;   // 8 bytes (requires 8-byte alignment)
};

class UnPaddedClass {
private:
  // no padding with this layout; fixed-width types make the sizes platform independent
  char         a;  // 1 byte
  std::int8_t  i8; // 1 byte
  std::int16_t c;  // 2 bytes
  std::int32_t b;  // 4 bytes
  std::int64_t d;  // 8 bytes

public:
  UnPaddedClass() :
  a(0x11),
  i8(0x55),
  c(0x3031),
  b(0x20222221),
  d(0x4044444444444441)
  {
    std::cout << "UnPaddedClass::UnPaddedClass(): default CTOR called for object at " << this << "\n";
  }

  ~UnPaddedClass() {
    std::cout << "UnPaddedClass::~UnPaddedClass(): DTOR called for object at " << this << "\n";
  }

  void logSizeInfo() const {
    std::cout << "UnPaddedClass::logSizeInfo(): sizeof(*this)         must be 16: " << sizeof(*this) << "\n"
              << "UnPaddedClass::logSizeInfo(): sizeof(UnPaddedClass) must be 16: " << sizeof(UnPaddedClass) << "\n"
              << "UnPaddedClass::logSizeInfo(): sizeof(char a)        must be 1:  " << sizeof(a) << "\n"
              << "UnPaddedClass::logSizeInfo(): sizeof(int8_t i8)     must be 1:  " << sizeof(i8) << "\n"
              << "UnPaddedClass::logSizeInfo(): sizeof(int32_t b)     must be 4:  " << sizeof(b) << "\n"
              << "UnPaddedClass::logSizeInfo(): sizeof(int16_t c)     must be 2:  " << sizeof(c) << "\n"
              << "UnPaddedClass::logSizeInfo(): sizeof(int64_t d)     must be 8:  " << sizeof(d) << "\n";
  }

  // The sizes printed above are also checked, at compile time
  static_assert(sizeof(a)  == 1, "UnPaddedClass::a must be 1 byte");
  static_assert(sizeof(i8) == 1, "UnPaddedClass::i8 must be 1 byte");
  static_assert(sizeof(b)  == 4, "UnPaddedClass::b must be 4 bytes");
  static_assert(sizeof(c)  == 2, "UnPaddedClass::c must be 2 bytes");
  static_assert(sizeof(d)  == 8, "UnPaddedClass::d must be 8 bytes");
};
static_assert(sizeof(UnPaddedClass) == 16, "UnPaddedClass must be exactly 16 bytes, without padding");

class C {
public:
  // We don't want these objects allocated on the heap: cannot use new() and
  // std::make_unique(); std::make_shared() can be used as it calls default
  // ctor, or any other ctor's by means of the global allocator, aka the
  // placement new, ::new
  // See: https://en.cppreference.com/w/cpp/memory/shared_ptr/make_shared:
  // 'The object is constructed as if by the expression
  //    ::new (pv) T(std::forward<Args>(args)...),
  // where pv is an internal void* pointer to storage suitable to hold an object
  // of type T.'
  // Placement new is faster than operator new() since it creates objects at an
  // already allocated and known memory address
  // See: https://en.cppreference.com/w/cpp/language/new#Placement_new
  void* operator new(std::size_t) = delete;
  void* operator new[](std::size_t) = delete;
  void operator delete(void*) = delete;
  void operator delete[](void*) = delete;

  // default ctor
  explicit C() :
  m_x(999)
  {
    std::cout << "C(): default CTOR called for object at " << this << "\n";
  }

  // another ctor
  explicit C(int x) :
  m_x(x)
  {
    std::cout << "C(int x): CTOR called for object at " << this << "\n";
  }

  // dtor
  ~C() {
    std::cout << "~C(): DTOR called for object at " << this << "\n";
  }

  int m_x {};
};

template <typename T>
class D {
  // this calls the default ctor and allocates on stack
  T t;
};

class nonaddressable {
  public:
  typedef double useless_type;

  useless_type operator&() const;
};
////////////////////////////////////////////////////////////////////////////////
// Everything below has internal linkage
namespace {

void logFuncName(const std::source_location loc = std::source_location::current()) {
  const bool color {memDump::useColor(std::cout)};
  std::cout << (color ? memDump::FGGREEN : "") << "\n>>> " << loc.function_name() << " <<<\n"
            << (color ? memDump::RESET_COLOR : "");
}

// Global/static storage that we dump in the examples: a real C++ object with
// static storage duration, constant-initialized to 10 bytes filled with 0xFF
constexpr std::size_t globalArrSize {10};

constexpr std::array<std::byte, globalArrSize> makeFilledArray(const std::byte value) {
  std::array<std::byte, globalArrSize> arr {};
  arr.fill(value);
  return arr;
}

std::array<std::byte, globalArrSize> globalArr {makeFilledArray(std::byte{0xFF})};

void logGlobalArr() {
  for (std::size_t i {0}; i < globalArr.size(); ++i) {
    std::cout << "globalArr["
              << i
              << "] = "
              << static_cast<unsigned short>(globalArr[i])
              << "  0x"
              << std::hex << std::uppercase
              << static_cast<unsigned short>(globalArr[i])
              << std::dec << std::nouppercase
              << "\n";
  }
}

void dumpMemoryCase_1() {
  logFuncName();
  // iptr is allocated on the stack, while the int pointed to is in the heap
  int* iptr = new int(0x01234567);
  // dump stack memory
  std::cout << "dumping stack memory at " << &iptr << "\n";
  memDump::dumpMemory(&iptr);
  // dump heap memory
  std::cout << "\ndumping heap memory at " << &(*iptr) << "\n";
  memDump::dumpMemory(&(*iptr));
  delete iptr;
}

void dumpMemoryCase_2() {
  logFuncName();
  // allocated on stack
  C cObj;
  std::cout << "dumping stack memory at " << &cObj << "\n";
  memDump::dumpMemory(&cObj);
}

void dumpMemoryCase_3() {
  logFuncName();
  // allocated on stack
  D<C> dObj;
  std::cout << "dumping stack memory at " << &dObj << "\n";
  memDump::dumpMemory(&dObj);
}

void dumpMemoryCase_4() {
  logFuncName();
  //auto up = std::make_unique<C>();  // WRONG: does not compile because new() is deleted: fatal error: call to deleted function 'operator new'
  std::shared_ptr<C> sp = std::make_shared<C>();  // OK: it calls ::new

  std::cout << "dumping heap memory at " << sp << "\n";
  // dump the pointed-to object: its size is sizeof(*sp), which dumpMemory(ptr) uses by itself
  memDump::dumpMemory(sp.get());

  int v = sp->m_x;

  std::cout << "\nv: " << v << " - 0x" << std::hex << v << std::dec
            << "\ndumping stack memory at " << &v << "\n";
  memDump::dumpMemory(&v);
}

void dumpMemoryCase_5() {
  logFuncName();
  std::shared_ptr<C> sp2 = std::make_shared<C>(2);  // OK: it calls ::new

  std::cout << "dumping heap memory at " << sp2 << "\n";
  memDump::dumpMemory(sp2.get());

  int v2 = sp2->m_x;

  std::cout << "\nv2: " << v2
            << "\ndumping stack memory at " << &v2 << "\n";
  memDump::dumpMemory(&v2);
}

void dumpMemoryCase_6() {
  logFuncName();
  unsigned char memory[sizeof(UnPaddedClass)];
  // fill all the array with the same value 0xFF
  std::fill_n(memory, sizeof(UnPaddedClass), 0xFF);

  std::cout << "dumping stack memory at " << &memory << "\n";
  memDump::dumpMemory(memory);  // the array is dumped by value: sizeof(memory) bytes
}

void dumpMemoryCase_7() {
  logFuncName();
  // Statically allocate the storage with automatic storage duration
  // which is large enough for any object of type UnPaddedClass
  alignas(UnPaddedClass) unsigned char memory[sizeof(UnPaddedClass)];
  // fill all the array with the same value 0xFF
  std::fill_n(memory, sizeof(UnPaddedClass), 0xFF);

  std::cout << "dumping stack memory at " << &memory << "\n";
  memDump::dumpMemory(memory);

  // Placement new: construct a UnPaddedClass object, placing it directly into the
  // pre-allocated storage at memory address memory
  UnPaddedClass* ptr = ::new (memory) UnPaddedClass();

  ptr->logSizeInfo();
  std::cout << "\ndumping placed new stack memory at " << ptr << "\n";
  memDump::dumpMemory(ptr);

  // We must **manually** call the object's destructor if its side effects are
  // depended by the program. Leaving this block scope automatically deallocates memory
  ptr->~UnPaddedClass();
}

void dumpMemoryCase_8() {
  logFuncName();
  logGlobalArr();
  std::cout << "dumping global/static memory at " << globalArr.data() << "\n";
  memDump::dumpMemory(globalArr);  // the std::array object itself: sizeof(globalArr) bytes
}

void dumpMemoryCase_9() {
  logFuncName();
  globalArr.fill(std::byte{0xAA});
  logGlobalArr();
  std::cout << "dumping global/static memory at " << globalArr.data() << "\n";
  memDump::dumpMemory(globalArr);
  globalArr.fill(std::byte{0xFF});
}

void dumpMemoryCase_10() {
  logFuncName();
  int v3 {0x00000004};
  std::cout << "dumping stack memory at " << &v3 << "\n";
  memDump::dumpMemory(&v3);
}

void dumpMemoryCase_11() {
  logFuncName();
  int v4 {0x0BDF1177};
  std::cout << "dumping stack memory at " << &v4 << "\n";
  memDump::dumpMemory(v4);
}

void dumpMemoryCase_12() {
  logFuncName();
  std::cout << "dumping stack memory\n";
  memDump::dumpMemory(0x00123456);
}

void dumpMemoryCase_13() {
  logFuncName();
  std::cout << "dumping stack memory\n";
  memDump::dumpMemory(1.0);
}

void dumpMemoryCase_14() {
  logFuncName();
  std::cout << "dumping stack memory\n";
  memDump::dumpMemory(static_cast<std::string>("Hello World!"));
}

void dumpMemoryCase_15() {
  logFuncName();
  std::cout << "dumping stack memory\n";
  memDump::dumpMemory("Hello World!"s);
}

void dumpMemoryCase_16() {
  logFuncName();
  std::cout << "dumping global/static memory\n";
  // pointer to the whole char[13] literal, terminating '\0' included: sizeof(char[13]) bytes
  memDump::dumpMemory(&"Hello World!");
}

void dumpMemoryCase_17() {
  logFuncName();
  std::cout << "dumping global/static memory\n";
  memDump::dumpMemory("Hello World!");
}

void dumpMemoryCase_18() {
  logFuncName();
  std::string s {"AAAAA"};  // A is 0x41
  std::cout << "main: dumping stack memory for std::string s of sizeof(s): " << sizeof(s) << " at " << &s << "\n";
  memDump::dumpMemory(s);

  std::cout << "\nmain: dumping stack memory for s.c_str() of s.length(): " << s.length() << " at " << static_cast<const void*>(s.c_str()) << "\n";
  memDump::dumpMemory(s.c_str());
}

void dumpMemoryCase_19() {
  logFuncName();
  nonaddressable* p = new nonaddressable;

  std::cout << "nonaddressable pointer at " << p << "\n";
  // dumpMemory(p) dumps the object p points to
  memDump::dumpMemory(p);
  delete p;
}

void dumpMemoryCase_20() {
  logFuncName();
  nonaddressable na;
  //nonaddressable *naptr1 = &na; // Compiler error here
  nonaddressable* naptr2 = std::addressof(na); // No compiler error with std::addressof()
  nonaddressable* naptr3 = std::addressof(na); // Same pointer, obtained again

  std::cout << "sizeof(na): " << sizeof(na)
            << "\nsizeof(nonaddressable): " << sizeof(nonaddressable)
            << "\n\ndumping stack memory at " << naptr2 << "\n";
  memDump::dumpMemory(naptr2);

  std::cout << "\ndumping stack memory at " << naptr3 << "\n";
  memDump::dumpMemory(naptr3);
}

void dumpMemoryCase_21() {
  logFuncName();
  std::cout << "sizeof(nonaddressable): " << sizeof(nonaddressable) << "\n";
  // Statically allocate the storage with automatic storage duration
  // which is large enough for any object of type nonaddressable
  alignas(nonaddressable) unsigned char memory[sizeof(nonaddressable)];
  // fill all the array with the same value 0xEE
  std::fill_n(memory, sizeof(nonaddressable), 0xEE);

  std::cout << "dumping stack memory at " << &memory << "\n";
  memDump::dumpMemory(memory);

  // Placement new: construct a nonaddressable object, placing it directly into the
  // pre-allocated storage at memory address memory
  nonaddressable* ptr = ::new (memory) nonaddressable();

  std::cout << "\ndumping new-placed stack memory at " << ptr << "\n";
  memDump::dumpMemory(ptr);

  // We must **manually** call the object's destructor if its side effects are
  // depended by the program. Leaving this block scope automatically deallocates memory
  ptr->~nonaddressable();
}

void dumpMemoryCase_22() {
  logFuncName();
  const char a[] {"A"};  // A is 0x41
  std::cout << "dumping stack memory at " << &a << "\n";
  memDump::dumpMemory(a, 1);
  std::cout << "dumping stack memory at " << &a << "\n";
  memDump::dumpMemory(&a, 2);

  char b[] {"B"};  // B is 0x42
  std::cout << "dumping stack memory at " << &b << "\n";
  memDump::dumpMemory(b, 1);
  std::cout << "dumping stack memory at " << &b << "\n";
  memDump::dumpMemory(&b, 2);

  const char c {'C'};  // C is 0x43
  std::cout << "dumping stack memory at " << static_cast<const void*>(&c) << "\n";
  memDump::dumpMemory(c);
  memDump::dumpMemory(&c, 1);
  memDump::dumpMemory(&c, 2);
  memDump::dumpMemory(&c, 5);

  char d {'D'};  // D is 0x44
  std::cout << "dumping stack memory at " << static_cast<void*>(&d) << "\n";
  memDump::dumpMemory(d);
  memDump::dumpMemory(&d, 1);
  memDump::dumpMemory(&d, 2);
  memDump::dumpMemory(&d, 500);  // should not crash
}

// Wrapper mimicking fmt::ptr
template <typename T>
constexpr const void* voidPtr(const T* p) noexcept {
  return static_cast<const void*>(p);
}

void dumpMemoryCase_23() {
  logFuncName();
  alignas(16) unsigned char raw[sizeof(PaddedClass)];
  std::memset(raw, 0xCC, sizeof raw);
  std::cout << "dumping stack memory at " << voidPtr(raw) << "\n";
  memDump::dumpMemory(raw, sizeof(PaddedClass), "'unsigned char' (raw)");
  auto* pe = new (raw) PaddedClass{'D', 0x55, 'E', 6.28};

  std::cout << "Total size: "  << sizeof(PaddedClass) << " bytes at address " << voidPtr(pe) << "\n";
  std::cout << "Offset of a: " << offsetof(PaddedClass, a) << "  at address " << voidPtr(&pe->a) << "\n";
  std::cout << "Offset of b: " << offsetof(PaddedClass, b) << "  at address " << voidPtr(&pe->b) << "\n";
  std::cout << "Offset of c: " << offsetof(PaddedClass, c) << "  at address " << voidPtr(&pe->c) << "\n";
  std::cout << "Offset of d: " << offsetof(PaddedClass, d) << " at address "  << voidPtr(&pe->d) << "\n";

  std::cout << "a: 0x" << std::hex << static_cast<int>(pe->a) << "\n";
  std::cout << "b: 0x" << pe->b << "\n";
  std::cout << "c: 0x" << static_cast<int>(pe->c) << "\n";
  std::cout << "d: "   << std::dec << pe->d << "\n";

  std::cout << "dumping stack memory at " << voidPtr(pe) << "\n";
  memDump::dumpMemory(pe, sizeof(PaddedClass), "PaddedClass (pe)");

  PaddedClass pe2{'A', 0x77, 'B', 3.14};
  std::cout << "dumping stack memory at " << voidPtr(&pe2) << "\n";
  memDump::dumpMemory(&pe2, sizeof(PaddedClass), "PaddedClass (pe2)");
}

void runExamples() {
  dumpMemoryCase_1();
  dumpMemoryCase_2();
  dumpMemoryCase_3();
  dumpMemoryCase_4();
  dumpMemoryCase_5();
  dumpMemoryCase_6();
  dumpMemoryCase_7();
  dumpMemoryCase_8();
  dumpMemoryCase_9();
  dumpMemoryCase_10();
  dumpMemoryCase_11();
  dumpMemoryCase_12();
  dumpMemoryCase_13();
  dumpMemoryCase_14();
  dumpMemoryCase_15();
  dumpMemoryCase_16();
  dumpMemoryCase_17();
  dumpMemoryCase_18();
  dumpMemoryCase_19();
  dumpMemoryCase_20();
  dumpMemoryCase_21();
  dumpMemoryCase_22();
  dumpMemoryCase_23();
}

}  // namespace
////////////////////////////////////////////////////////////////////////////////
int main () {
  std::cout << memDump::versionInfo();
  memDump::checkEndianness();
  runExamples();
  return 0;
}
