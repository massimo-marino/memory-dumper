//
// test_dispatch.cpp
//
// dumpMemory(x) and dumpMemory(ptr, size): what is dumped for each kind of argument, and the
// label that goes with it. Whatever cannot be dumped is checked at compile time (the concepts
// here, and the programs that must not compile in tests/CMakeLists.txt)
//
#include "support.h"
#include <mutex>

#include <array>
#include <cstring>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace mdt;
namespace md = memDump;

class Dispatch : public StateFixture {
protected:
  // The dump of the bytes at 'p' with a label, as the reference says
  static std::string expect(const void* p, std::size_t size, const std::string& label) {
    Expected e;
    e.start = reinterpret_cast<uptr_t>(p);
    e.declaredSize = size;
    e.label = label;
    e.bytes = bytesAt(p, size);
    return reference(e);
  }
  template <typename... Args>
  static std::string run(Args&&... args) {
    std::ostringstream os;
    md::dumpMemory(std::forward<Args>(args)..., os);
    return os.str();
  }
};

struct Plain { int a; char b; };
struct Packed3 { char a; char b; char c; };
struct Base { virtual ~Base() = default; int x {1}; };
struct Derived : Base { int y {2}; };
struct alignas(32) Aligned { char c; };
struct Bits { unsigned a : 3; unsigned b : 5; };
union Union { int i; char c[8]; };
enum Enum { First = 7 };
enum class Strong : unsigned char { A = 0xAB };
struct Empty {};
struct Incomplete;
struct NoAddress { int v {0x1234}; void operator&() const = delete; };

////////////////////////////////////////////////////////////////////////////////
// The concepts the overloads are chosen with
using md::detail::ObjectPointer;
using md::detail::CharPointer;
using md::detail::SizelessPointer;
using md::detail::SmartPointer;
using md::detail::ValueDumpable;
using md::detail::ContiguousContainer;

TEST(Concepts, ObjectPointer) {
  static_assert(ObjectPointer<int*>);
  static_assert(ObjectPointer<const int*>);
  static_assert(ObjectPointer<volatile int*>);
  static_assert(ObjectPointer<int* const>);
  static_assert(ObjectPointer<Plain*>);
  static_assert(ObjectPointer<Derived*>);
  static_assert(ObjectPointer<Base*>);
  static_assert(ObjectPointer<int**>);
  static_assert(ObjectPointer<int (*)[4]>);
  static_assert(ObjectPointer<char (*)[13]>);
  static_assert(ObjectPointer<Empty*>);
  static_assert(ObjectPointer<Union*>);
  static_assert(ObjectPointer<Enum*>);
  static_assert(ObjectPointer<bool*>);
  static_assert(ObjectPointer<double*>);
  static_assert(ObjectPointer<void (**)()>);  // a pointer to a pointer to a function is a pointer to an object
  static_assert(!ObjectPointer<void*>);
  static_assert(!ObjectPointer<const void*>);
  static_assert(!ObjectPointer<char*>);
  static_assert(!ObjectPointer<const char*>);
  static_assert(!ObjectPointer<unsigned char*>);
  static_assert(!ObjectPointer<signed char*>);
  static_assert(!ObjectPointer<std::byte*>);
  static_assert(!ObjectPointer<char8_t*>);
  static_assert(!ObjectPointer<void (*)()>);
  static_assert(!ObjectPointer<Incomplete*>);
  static_assert(!ObjectPointer<int (*)[]>);
  static_assert(!ObjectPointer<int>);
  static_assert(!ObjectPointer<std::unique_ptr<int>>);
  static_assert(!ObjectPointer<std::nullptr_t>);
}

TEST(Concepts, CharPointer) {
  static_assert(CharPointer<char*>);
  static_assert(CharPointer<const char*>);
  static_assert(CharPointer<volatile char*>);
  static_assert(CharPointer<const volatile char*>);
  static_assert(CharPointer<char* const>);
  static_assert(!CharPointer<unsigned char*>);
  static_assert(!CharPointer<signed char*>);
  static_assert(!CharPointer<char**>);
  static_assert(!CharPointer<wchar_t*>);
  static_assert(!CharPointer<char8_t*>);
  static_assert(!CharPointer<char>);
  static_assert(!CharPointer<char[4]>);
}

TEST(Concepts, SizelessPointer) {
  static_assert(SizelessPointer<void*>);
  static_assert(SizelessPointer<const void*>);
  static_assert(SizelessPointer<volatile void*>);
  static_assert(SizelessPointer<unsigned char*>);
  static_assert(SizelessPointer<const unsigned char*>);
  static_assert(SizelessPointer<signed char*>);
  static_assert(SizelessPointer<std::byte*>);
  static_assert(SizelessPointer<const std::byte*>);
  static_assert(SizelessPointer<char8_t*>);
  static_assert(SizelessPointer<void (*)()>);
  static_assert(SizelessPointer<int (*)(int)>);
  static_assert(SizelessPointer<Incomplete*>);
  static_assert(SizelessPointer<int (*)[]>);
  static_assert(!SizelessPointer<int*>);
  static_assert(!SizelessPointer<char*>);
  static_assert(!SizelessPointer<Plain*>);
  static_assert(!SizelessPointer<int>);
}

TEST(Concepts, EveryPointerIsExactlyOneKind) {
  static_assert(ObjectPointer<int*> + CharPointer<int*> + SizelessPointer<int*> == 1);
  static_assert(ObjectPointer<char*> + CharPointer<char*> + SizelessPointer<char*> == 1);
  static_assert(ObjectPointer<void*> + CharPointer<void*> + SizelessPointer<void*> == 1);
  static_assert(ObjectPointer<Incomplete*> + CharPointer<Incomplete*> + SizelessPointer<Incomplete*> == 1);
  static_assert(ObjectPointer<std::byte*> + CharPointer<std::byte*> + SizelessPointer<std::byte*> == 1);
}

TEST(Concepts, SmartPointer) {
  static_assert(SmartPointer<std::unique_ptr<int>>);
  static_assert(SmartPointer<std::unique_ptr<int, void (*)(int*)>>);
  static_assert(SmartPointer<std::shared_ptr<int>>);
  static_assert(SmartPointer<std::unique_ptr<int[]>>);
  static_assert(SmartPointer<std::shared_ptr<void>>);
  static_assert(!SmartPointer<std::weak_ptr<int>>);
  static_assert(!SmartPointer<int*>);
  static_assert(!SmartPointer<int>);
  static_assert(!SmartPointer<std::vector<int>>);
}

TEST(Concepts, ValueDumpable) {
  static_assert(ValueDumpable<int>);
  static_assert(ValueDumpable<double>);
  static_assert(ValueDumpable<Plain>);
  static_assert(ValueDumpable<int[4]>);
  static_assert(ValueDumpable<char[13]>);
  static_assert(ValueDumpable<std::array<int, 3>>);
  static_assert(ValueDumpable<std::string>);
  static_assert(ValueDumpable<std::vector<int>>);
  static_assert(ValueDumpable<Empty>);
  static_assert(ValueDumpable<Enum>);
  static_assert(ValueDumpable<int Plain::*>);
  static_assert(ValueDumpable<bool>);
  static_assert(!ValueDumpable<int*>);
  static_assert(!ValueDumpable<char*>);
  static_assert(!ValueDumpable<std::unique_ptr<int>>);
  static_assert(!ValueDumpable<std::shared_ptr<int>>);
  static_assert(!ValueDumpable<std::ostream>);
  static_assert(!ValueDumpable<std::ostringstream>);
  static_assert(!ValueDumpable<std::ios_base>);
  static_assert(!ValueDumpable<std::nullptr_t>);
  static_assert(!ValueDumpable<void>);
  static_assert(!ValueDumpable<void()>);
  static_assert(!ValueDumpable<int(int)>);
  static_assert(!ValueDumpable<Incomplete>);
  static_assert(!ValueDumpable<int[]>);
}

struct MyContiguous {
  int* d; std::size_t n;
  int* data() const { return d; }
  std::size_t size() const { return n; }
  int* begin() const { return d; }
  int* end() const { return d + n; }
};
struct ListLike {  // size and data, but the iterator is not contiguous
  const int* data() const { return nullptr; }
  std::size_t size() const { return 0; }
  std::list<int>::const_iterator begin() const { return {}; }
  std::list<int>::const_iterator end() const { return {}; }
};
struct DataOnly { int* data() const { return nullptr; } };
struct VoidData {
  const void* data() const { return nullptr; }
  std::size_t size() const { return 0; }
  const char* begin() const { return nullptr; }
};

TEST(Concepts, ContiguousContainer) {
  static_assert(ContiguousContainer<std::vector<int>>);
  static_assert(ContiguousContainer<std::vector<Plain>>);
  static_assert(ContiguousContainer<std::vector<char>>);
  static_assert(ContiguousContainer<std::string>);
  static_assert(ContiguousContainer<std::wstring>);
  static_assert(ContiguousContainer<std::u8string>);
  static_assert(ContiguousContainer<std::string_view>);
  static_assert(ContiguousContainer<std::span<int>>);
  static_assert(ContiguousContainer<std::span<const int>>);
  static_assert(ContiguousContainer<std::span<int, 4>>);
  static_assert(ContiguousContainer<std::span<const std::byte>>);
  static_assert(ContiguousContainer<MyContiguous>);
  static_assert(!ContiguousContainer<std::array<int, 3>>);   // an array is its elements: dumped by value
  static_assert(!ContiguousContainer<std::array<int, 0>>);
  static_assert(!ContiguousContainer<int[4]>);
  static_assert(!ContiguousContainer<std::list<int>>);
  static_assert(!ContiguousContainer<std::deque<int>>);
  static_assert(!ContiguousContainer<std::map<int, int>>);
  static_assert(!ContiguousContainer<std::set<int>>);
  static_assert(!ContiguousContainer<std::vector<bool>>);
  static_assert(!ContiguousContainer<ListLike>);
  static_assert(!ContiguousContainer<DataOnly>);
  static_assert(!ContiguousContainer<VoidData>);
  static_assert(!ContiguousContainer<int>);
  static_assert(!ContiguousContainer<int*>);
  static_assert(!ContiguousContainer<Plain>);
  static_assert(!ContiguousContainer<Incomplete>);
  static_assert(!ContiguousContainer<void>);
}

////////////////////////////////////////////////////////////////////////////////
// dumpMemory(ptr)
TEST_F(Dispatch, PointerToAnIntDumpsTheInt) {
  int x {0x01234567};
  EXPECT_EQ(run(&x), expect(&x, 4, "int"));
  const int cx {0x76543210};
  EXPECT_EQ(run(&cx), expect(&cx, 4, "const int"));
  volatile int vx {0x0A0B0C0D};
  EXPECT_EQ(run(&vx), expect(const_cast<const int*>(&vx), 4, "volatile int"));
}

TEST_F(Dispatch, PointerToStructures) {
  Plain p {0x11223344, 'z'};
  std::memset(reinterpret_cast<char*>(&p) + 5, 0, sizeof p - 5);
  EXPECT_EQ(run(&p), expect(&p, sizeof p, "(anonymous namespace)::Plain"));
  const std::string text {run(&p)};
  EXPECT_NE(text.find("Type (anonymous namespace)::Plain of 8 bytes"), std::string::npos) << text;
  Packed3 q {'a', 'b', 'c'};
  EXPECT_NE(run(&q).find("of 3 bytes"), std::string::npos);
  Aligned a {};
  EXPECT_NE(run(&a).find("of 32 bytes"), std::string::npos);
  Empty e;
  EXPECT_NE(run(&e).find("of 1 byte - "), std::string::npos);
  Bits bits {5, 17};
  EXPECT_NE(run(&bits).find("of 4 bytes"), std::string::npos);
  Union u {};
  EXPECT_NE(run(&u).find("of 8 bytes"), std::string::npos);
}

TEST_F(Dispatch, PointerToAnEnumAndABool) {
  Enum e {First};
  EXPECT_NE(run(&e).find("of " + std::to_string(sizeof(Enum)) + " bytes"), std::string::npos);
  Strong s {Strong::A};
  const std::string text {run(&s)};
  EXPECT_NE(text.find("of 1 byte - "), std::string::npos);
  EXPECT_NE(text.find("<AB>"), std::string::npos);
  bool b {true};
  EXPECT_NE(run(&b).find("<01>"), std::string::npos);
}

TEST_F(Dispatch, PointerToAPolymorphicBaseDumpsTheBaseOnly) {
  Derived d;
  Base* base {&d};
  const std::string text {run(base)};
  EXPECT_NE(text.find("of " + std::to_string(sizeof(Base)) + " bytes"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size(), sizeof(Base));
  const std::string whole {run(&d)};
  EXPECT_EQ(tokensOf(whole).size(), sizeof(Derived));
}

TEST_F(Dispatch, PointerToAPointerDumpsThePointer) {
  int x {5};
  int* p {&x};
  const std::string text {run(&p)};
  EXPECT_NE(text.find("of 8 bytes"), std::string::npos);
  EXPECT_NE(text.find("Type int* of 8 bytes"), std::string::npos);
  const void* vp {&x};
  EXPECT_NE(run(&vp).find("Type const void* of 8 bytes"), std::string::npos);
}

TEST_F(Dispatch, PointerToAnArray) {
  int a[4] {1, 2, 3, 4};
  const std::string text {run(&a)};
  EXPECT_NE(text.find("Type int [4] of 16 bytes"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size(), 16u);
  char s[13] {"Hello World!"};
  const std::string str {run(&s)};
  EXPECT_NE(str.find("Type char [13] of 13 bytes"), std::string::npos);
  EXPECT_NE(str.find("00>"), std::string::npos);  // the terminator is part of the array
}

TEST_F(Dispatch, PointerToAPointerToAFunction) {
  void (*fn)() {nullptr};
  EXPECT_NE(run(&fn).find("Type void (*)() of 8 bytes"), std::string::npos);
}

TEST_F(Dispatch, ConstAndVolatilePointers) {
  int x {0x42};
  int* const cp {&x};
  EXPECT_EQ(run(cp), run(&x));
  const int* const ccp {&x};
  EXPECT_NE(run(ccp).find("Type const int of 4 bytes"), std::string::npos);
}

TEST_F(Dispatch, TemporaryAndNamedPointersAreTheSame) {
  int x {9};
  int* p {&x};
  EXPECT_EQ(run(p), run(&x));
  EXPECT_EQ(run(static_cast<int*>(&x)), run(&x));
  const auto get = [&] { return &x; };
  EXPECT_EQ(run(get()), run(&x));
}

TEST_F(Dispatch, ANullObjectPointerSaysSo) {
  int* none {nullptr};
  EXPECT_EQ(run(none), nothing("null pointer"));
  Plain* noPlain {nullptr};
  EXPECT_EQ(run(noPlain), nothing("null pointer"));
}

TEST_F(Dispatch, AWildPointerDoesNotCrash) {
  int* wild {reinterpret_cast<int*>(0x10)};
  const auto tokens {tokensOf(run(wild))};
  ASSERT_EQ(tokens.size(), 4u);
  for (const std::string& t : tokens) {
    EXPECT_EQ(t, "??");
  }
  int* kernel {reinterpret_cast<int*>(0xFFFFFFFF80000000ULL)};
  EXPECT_EQ(tokensOf(run(kernel)).size(), 4u);
}

TEST_F(Dispatch, ADanglingPointerDoesNotCrash) {
  auto* p {new Plain{1, 2}};
  volatile std::uintptr_t address {reinterpret_cast<std::uintptr_t>(p)};
  delete p;
  Plain* dangling {reinterpret_cast<Plain*>(address)};  // freed: dumping it is the point
  EXPECT_EQ(tokensOf(run(dangling)).size(), sizeof(Plain));  // whatever is there is shown, or ??
}

TEST_F(Dispatch, ARawPointerToAnObjectWithADeletedAddressOperator) {
  NoAddress n;
  NoAddress* p {std::addressof(n)};
  EXPECT_NE(run(p).find("34 12"), std::string::npos);
  EXPECT_NE(run(n).find("34 12"), std::string::npos);  // by value too: std::addressof inside
}

////////////////////////////////////////////////////////////////////////////////
// dumpMemory(char*)
TEST_F(Dispatch, CharPointersDumpTheString) {
  char buffer[] {"abcde"};
  const char* c {buffer};
  char* m {buffer};
  volatile char vbuf[4] {'v', 'o', 'l', 0};
  const volatile char* cv {vbuf};
  EXPECT_NE(run(c).find("Type const char[5] of 5 bytes"), std::string::npos);
  EXPECT_EQ(run(m), run(c));
  EXPECT_TRUE(showsBytes(run(const_cast<const char*>(buffer)), "61 62 63 64 65"));
  const std::string v {run(cv)};
  EXPECT_NE(v.find("Type const char[3] of 3 bytes"), std::string::npos);
  EXPECT_TRUE(showsBytes(v, "76 6F 6C")) << v;
  char* const constPointer {buffer};
  EXPECT_EQ(run(constPointer), run(c));
}

TEST_F(Dispatch, AStringLiteralIsAnArrayDumpedWhole) {
  const std::string text {run("Hello")};
  EXPECT_NE(text.find("Type const char [6] of 6 bytes"), std::string::npos);
  EXPECT_TRUE(showsBytes(text, "48 65 6C 6C 6F 00")) << text;  // the terminator is part of the array
}

TEST_F(Dispatch, ACharArrayVariableIsDumpedWhole) {
  char a[8] {"abc"};
  const std::string text {run(a)};
  EXPECT_NE(text.find("Type char [8] of 8 bytes"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size(), 8u);
}

TEST_F(Dispatch, ASingleCharIsDumpedByValue) {
  const char c {'C'};
  const std::string text {run(c)};
  EXPECT_NE(text.find("<43>"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size(), 1u);
}

////////////////////////////////////////////////////////////////////////////////
// Smart pointers
TEST_F(Dispatch, UniquePointerDumpsTheObjectItOwns) {
  auto p {std::make_unique<int>(0x01020304)};
  EXPECT_EQ(run(p), run(p.get()));
  EXPECT_NE(run(p).find("Type int of 4 bytes"), std::string::npos);
  EXPECT_NE(run(p).find("04 03 02 01"), std::string::npos);
  const std::unique_ptr<int> q {std::move(p)};
  EXPECT_EQ(run(p), run(static_cast<const int*>(nullptr)));  // what was moved from owns nothing
}

TEST_F(Dispatch, SharedPointerDumpsTheObjectItOwns) {
  auto p {std::make_shared<Plain>(Plain{1, 2})};
  EXPECT_EQ(run(p), run(p.get()));
  const auto q {p};
  EXPECT_EQ(run(q), run(p));
}

TEST_F(Dispatch, AnEmptySmartPointerSaysNullPointer) {
  std::unique_ptr<int> u;
  std::shared_ptr<int> s;
  EXPECT_EQ(run(u), nothing("null pointer"));
  EXPECT_EQ(run(s), nothing("null pointer"));
}

TEST_F(Dispatch, UniquePointerWithACustomDeleter) {
  auto deleter = [] (int* p) { delete p; };
  std::unique_ptr<int, decltype(deleter)> p {new int{0x55}, deleter};
  EXPECT_EQ(run(p), run(p.get()));
  std::unique_ptr<int, void (*)(int*)> q {new int{0x66}, [] (int* x) { delete x; }};
  EXPECT_EQ(run(q), run(q.get()));
}

TEST_F(Dispatch, SmartPointerToChar) {
  auto p {std::make_unique<char>('Q')};
  const std::string text {run(p)};
  EXPECT_NE(text.find("<51>"), std::string::npos);  // one char, not a string
  EXPECT_EQ(tokensOf(text).size(), 1u);
}

TEST_F(Dispatch, SmartPointerToAnObjectWithABase) {
  std::shared_ptr<Base> p {std::make_shared<Derived>()};
  EXPECT_EQ(tokensOf(run(p)).size(), sizeof(Base));
}

TEST_F(Dispatch, TheOwnedObjectIsNotTheSmartPointer) {
  auto p {std::make_shared<std::array<byte_t, 3>>()};
  EXPECT_EQ(tokensOf(run(p)).size(), 3u);
}

////////////////////////////////////////////////////////////////////////////////
// By value
TEST_F(Dispatch, ScalarsByValue) {
  const int i {0x0BDF1177};
  const std::string text {run(i)};
  EXPECT_NE(text.find("77 11 DF 0B"), std::string::npos);
  EXPECT_EQ(tokensOf(run(0x00123456)).size(), 4u);
  EXPECT_EQ(tokensOf(run(1.0)).size(), 8u);
  EXPECT_NE(run(1.0).find("00 00 00 00  00 00 F0 3F"), std::string::npos);
  EXPECT_EQ(tokensOf(run(1.0f)).size(), 4u);
  EXPECT_EQ(tokensOf(run(static_cast<short>(1))).size(), 2u);
  EXPECT_EQ(tokensOf(run(true)).size(), 1u);
  EXPECT_EQ(tokensOf(run(1.0L)).size(), sizeof(long double));
  EXPECT_EQ(tokensOf(run(L'x')).size(), sizeof(wchar_t));
  EXPECT_EQ(tokensOf(run(u8'x')).size(), 1u);
  EXPECT_EQ(tokensOf(run(std::byte{7})).size(), 1u);
  EXPECT_EQ(tokensOf(run(__int128{1})).size(), 16u);
}

TEST_F(Dispatch, TheDumpOfAVariableIsTheDumpOfItsAddress) {
  double d {3.5};
  EXPECT_EQ(run(d), run(&d));
  Plain p {1, 2};
  EXPECT_EQ(run(p), run(&p));
}

TEST_F(Dispatch, TheAddressDumpedIsTheAddressOfTheVariableAndNotOfACopy) {
  int x {1};
  const std::string text {run(x)};
  EXPECT_NE(text.find("starts at: 0x" + hexOf(reinterpret_cast<uptr_t>(&x)) + "\n"), std::string::npos);
  const int& ref {x};
  EXPECT_NE(run(ref).find("starts at: 0x" + hexOf(reinterpret_cast<uptr_t>(&x)) + "\n"), std::string::npos);
}

TEST_F(Dispatch, ConstAndVolatileVariables) {
  const int c {5};
  volatile int v {6};
  const volatile int cv {7};
  EXPECT_NE(run(c).find("Type const int of 4 bytes"), std::string::npos);
  EXPECT_EQ(tokensOf(run(v)).size(), 4u);
  EXPECT_EQ(tokensOf(run(cv)).size(), 4u);
}

TEST_F(Dispatch, TemporariesAreDumped) {
  EXPECT_EQ(tokensOf(run(Plain{1, 2})).size(), sizeof(Plain));
  EXPECT_EQ(tokensOf(run(std::string("abc"))).size(), 3u);
  EXPECT_EQ(tokensOf(run(std::array<byte_t, 5>{})).size(), 5u);
}

TEST_F(Dispatch, ArraysByValue) {
  int a[4] {0x11, 0x22, 0x33, 0x44};
  const std::string text {run(a)};
  EXPECT_NE(text.find("Type int [4] of 16 bytes"), std::string::npos);
  EXPECT_NE(text.find("11 00 00 00  22 00 00 00  33 00 00 00  44 00 00 00"), std::string::npos);
  int m[2][3] {};
  EXPECT_NE(run(m).find("Type int [2][3] of 24 bytes"), std::string::npos);
  const byte_t raw[3] {1, 2, 3};
  EXPECT_NE(run(raw).find("Type const unsigned char [3] of 3 bytes"), std::string::npos);
  unsigned char memory[16];
  std::memset(memory, 0xFF, sizeof memory);
  EXPECT_NE(run(memory).find("FF FF FF FF  FF FF FF FF  FF FF FF FF  FF FF FF FF"), std::string::npos);
}

TEST_F(Dispatch, StdArrayIsDumpedByValueNotAsAContainer) {
  std::array<std::byte, 10> a;
  a.fill(std::byte{0xFF});
  const std::string text {run(a)};
  EXPECT_NE(text.find("Type std::array<std::byte, 10> of 10 bytes"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size(), 10u);
  std::array<int, 0> none;
  const std::string zero {run(none)};
  EXPECT_EQ(tokensOf(zero).size(), sizeof(none));
  std::array<int, 3> three {1, 2, 3};
  EXPECT_EQ(run(three), run(&three));
}

TEST_F(Dispatch, MemberPointersAndSimilar) {
  int Plain::*mp {&Plain::a};
  EXPECT_EQ(tokensOf(run(mp)).size(), sizeof(mp));
  void (Base::*fn)() {nullptr};
  EXPECT_EQ(tokensOf(run(fn)).size(), sizeof(fn));
}

TEST_F(Dispatch, StdFunctionAndOtherOpaqueObjects) {
  std::function<void()> f {[] {}};
  EXPECT_EQ(tokensOf(run(f)).size(), sizeof(f));
  std::mutex mutex;
  EXPECT_EQ(tokensOf(run(mutex)).size(), sizeof(mutex));
}

TEST_F(Dispatch, ObjectsWithPaddingShowTheirBytes) {
  struct Padded { char c; int i; };
  Padded p;
  std::memset(&p, 0xCD, sizeof p);
  p.c = 1;
  p.i = 2;
  const auto tokens {tokensOf(run(p))};
  ASSERT_EQ(tokens.size(), 8u);
  EXPECT_EQ(tokens[1], "CD");  // the padding
}

TEST_F(Dispatch, BitFields) {
  Bits b {};
  std::memset(&b, 0, sizeof b);
  b.a = 5;
  b.b = 17;
  EXPECT_EQ(tokensOf(run(b)).size(), sizeof b);
}

TEST_F(Dispatch, ObjectsOfEveryAlignment) {
  alignas(64) char big[128] {};
  for (std::size_t offset {0}; offset < 20; ++offset) {
    EXPECT_EQ(tokensOf(run(*reinterpret_cast<Packed3*>(big + offset))).size(), 3u) << offset;
  }
}

TEST_F(Dispatch, EmptyClassIsOneByte) {
  Empty e;
  EXPECT_EQ(tokensOf(run(e)).size(), 1u);
}

////////////////////////////////////////////////////////////////////////////////
// Containers
TEST_F(Dispatch, VectorDumpsItsElements) {
  std::vector<int> v {1, 2, 3};
  const std::string text {run(v)};
  EXPECT_EQ(text, expect(v.data(), 12, "std::vector<int> (3 elements)"));
  EXPECT_NE(text.find("<01 00 00 00  02 00 00 00  03 00 00 00>"), std::string::npos);
}

TEST_F(Dispatch, AVectorOfOneElement) {
  std::vector<int> v {9};
  EXPECT_EQ(run(v), expect(v.data(), 4, "std::vector<int> (1 element)"));
}

TEST_F(Dispatch, AnEmptyVectorIsZeroSizeAndNotANullPointer) {
  std::vector<int> v;
  EXPECT_EQ(run(v), nothing("zero size"));
  v.reserve(10);  // data() is not null, size is 0
  EXPECT_EQ(run(v), nothing("zero size"));
  std::string s;
  EXPECT_EQ(run(s), nothing("zero size"));
  std::string_view sv;
  EXPECT_EQ(run(sv), nothing("zero size"));
  std::span<int> sp;
  EXPECT_EQ(run(sp), nothing("zero size"));
}

TEST_F(Dispatch, StringDumpsItsCharactersWithoutTheTerminator) {
  const std::string s {"Hello World!"};
  EXPECT_EQ(run(s), expect(s.data(), 12, "std::basic_string<char> (12 elements)"));
  EXPECT_EQ(tokensOf(run(std::string{"Hello World!"})).size(), 12u);
}

TEST_F(Dispatch, ShortAndLongStrings) {
  // a short string is inside the object, a long one on the heap: both are dumped where they are
  const std::string small(5, 'A');
  const std::string big(500, 'B');
  EXPECT_EQ(run(small), expect(small.data(), 5, "std::basic_string<char> (5 elements)"));
  EXPECT_EQ(run(big), expect(big.data(), 500, "std::basic_string<char> (500 elements)"));
  const std::string empty;
  EXPECT_EQ(run(empty), nothing("zero size"));
}

TEST_F(Dispatch, StringsWithEmbeddedZeros) {
  const std::string s {"a\0b\0c", 5};
  const auto tokens {tokensOf(run(s))};
  ASSERT_EQ(tokens.size(), 5u);
  EXPECT_EQ(tokens[1], "00");
  EXPECT_EQ(tokens[2], "62");
}

TEST_F(Dispatch, WideAndUtf8Strings) {
  const std::wstring w {L"ab"};
  EXPECT_EQ(tokensOf(run(w)).size(), 2 * sizeof(wchar_t));
  const std::u8string u {u8"abc"};
  EXPECT_EQ(tokensOf(run(u)).size(), 3u);
  const std::u16string u16 {u"abc"};
  EXPECT_EQ(tokensOf(run(u16)).size(), 6u);
}

TEST_F(Dispatch, StringViewDumpsTheViewedCharacters) {
  const std::string s {"Hello World!"};
  const std::string_view sv {std::string_view{s}.substr(6, 5)};
  EXPECT_EQ(run(sv), expect(s.data() + 6, 5, "std::basic_string_view<char> (5 elements)"));
}

TEST_F(Dispatch, SpanDumpsItsElements) {
  std::array<int, 4> a {1, 2, 3, 4};
  std::span<int> dynamic {a};
  std::span<int, 4> fixed {a};
  std::span<const int> view {a.data() + 1, 2};
  EXPECT_EQ(run(dynamic), expect(a.data(), 16, "std::span<int> (4 elements)"));
  EXPECT_EQ(run(fixed), expect(a.data(), 16, "std::span<int, 4> (4 elements)"));
  EXPECT_EQ(run(view), expect(a.data() + 1, 8, "std::span<const int> (2 elements)"));
}

TEST_F(Dispatch, ContainersOfStructures) {
  std::vector<Plain> v(3);
  std::memset(v.data(), 0, 3 * sizeof(Plain));
  const std::string text {run(v)};
  EXPECT_EQ(tokensOf(text).size(), 3 * sizeof(Plain));
  EXPECT_NE(text.find("(3 elements) of 24 bytes"), std::string::npos);
}

TEST_F(Dispatch, ByteContainers) {
  std::vector<std::byte> v {std::byte{1}, std::byte{2}};
  EXPECT_NE(run(v).find("Type std::vector<std::byte> (2 elements) of 2 bytes"), std::string::npos);
  std::vector<unsigned char> u {1, 2, 3};
  EXPECT_NE(run(u).find("(3 elements) of 3 bytes"), std::string::npos);
  std::span<const std::byte> s {v};
  EXPECT_EQ(tokensOf(run(s)).size(), 2u);
}

TEST_F(Dispatch, ConstAndTemporaryContainers) {
  const std::vector<int> v {1, 2};
  EXPECT_NE(run(v).find("Type std::vector<int> (2 elements)"), std::string::npos);
  EXPECT_EQ(tokensOf(run(std::vector<int>{1, 2, 3})).size(), 12u);
  EXPECT_EQ(tokensOf(run(std::string(7, 'x'))).size(), 7u);
}

TEST_F(Dispatch, ContainersThatAreNotContiguousAreDumpedAsObjects) {
  std::list<int> l {1, 2, 3};
  std::deque<int> d {1, 2, 3};
  std::map<int, int> m {{1, 2}};
  std::set<int> s {1};
  std::vector<bool> b(100, true);
  EXPECT_EQ(tokensOf(run(l)).size(), sizeof l);
  EXPECT_EQ(tokensOf(run(d)).size(), sizeof d);
  EXPECT_EQ(tokensOf(run(m)).size(), sizeof m);
  EXPECT_EQ(tokensOf(run(s)).size(), sizeof s);
  EXPECT_EQ(tokensOf(run(b)).size(), sizeof b);
  EXPECT_EQ(run(l).find("elements"), std::string::npos);
}

TEST_F(Dispatch, ACustomContiguousContainer) {
  int data[3] {7, 8, 9};
  MyContiguous c {data, 3};
  const std::string text {run(c)};
  EXPECT_NE(text.find("(anonymous namespace)::MyContiguous (3 elements) of 12 bytes"), std::string::npos) << text;
  EXPECT_TRUE(showsBytes(text, "07 00 00 00 08 00 00 00 09 00 00 00")) << text;
  MyContiguous none {nullptr, 0};
  EXPECT_EQ(run(none), nothing("zero size"));
}

TEST_F(Dispatch, AContainerWhoseDataIsNullButWhoseSizeIsNot) {
  int unused;
  (void)unused;
  MyContiguous broken {nullptr, 5};
  EXPECT_EQ(run(broken), nothing("null pointer"));  // not a crash
}

TEST_F(Dispatch, AContainerWhoseSizeIsHuge) {
  // a container with a corrupted size (the sort of thing a dumper is used for): the size of the
  // bytes is count * sizeof(element), which can wrap; whatever happens, there is no crash and the
  // limit holds
  int data[4] {1, 2, 3, 4};
  md::setMaxDumpSize(64);
  for (const std::size_t count : {std::numeric_limits<std::size_t>::max(), std::numeric_limits<std::size_t>::max() / 4,
                                  std::numeric_limits<std::size_t>::max() / 4 + 1, std::size_t{1} << 62, std::size_t{1} << 40}) {
    MyContiguous broken {data, count};
    const std::string text {run(broken)};
    EXPECT_EQ(text.rfind("[memDump:dumpMemory]", 0), 0u) << count;
    EXPECT_LE(tokensOf(text).size(), 64u) << count;
  }
}

TEST_F(Dispatch, TheLimitAppliesToContainers) {
  std::vector<byte_t> v(5000, 0x11);
  md::setMaxDumpSize(100);
  const std::string text {run(v)};
  EXPECT_EQ(tokensOf(text).size(), 100u);
  EXPECT_NE(text.find("output truncated: 100 of 5000 bytes shown"), std::string::npos);
}

////////////////////////////////////////////////////////////////////////////////
// dumpMemory(ptr, size): the label depends on the type and on the size
TEST_F(Dispatch, ExactSizeIsLabelledWithTheType) {
  int a[4] {1, 2, 3, 4};
  EXPECT_EQ(run(&a[0], sizeof(int)), expect(a, 4, "int"));
  EXPECT_EQ(run(static_cast<const int*>(a), sizeof(int)), expect(a, 4, "const int"));
}

TEST_F(Dispatch, AMultipleOfTheSizeIsLabelledWithTheNumberOfElements) {
  int a[4] {1, 2, 3, 4};
  EXPECT_EQ(run(a, 3 * sizeof(int)), expect(a, 12, "int (3 elements)"));
  EXPECT_EQ(run(a, 2 * sizeof(int)), expect(a, 8, "int (2 elements)"));
  EXPECT_EQ(run(a, 100 * sizeof(int)).find("Type int (100 elements) of 400 bytes"), run(a, 100 * sizeof(int)).find("Type"));
}

TEST_F(Dispatch, ASizeThatIsNotAMultipleHasNoLabel) {
  int a[4] {1, 2, 3, 4};
  EXPECT_EQ(run(a, 5), expect(a, 5, ""));
  EXPECT_EQ(run(a, 1), expect(a, 1, ""));
  EXPECT_EQ(run(a, 7), expect(a, 7, ""));
}

TEST_F(Dispatch, ZeroSizeAndNullPointerWithATypedPointer) {
  int a[1] {};
  EXPECT_EQ(run(a, 0), nothing("zero size"));
  int* none {nullptr};
  EXPECT_EQ(run(none, 4), nothing("null pointer"));
}

TEST_F(Dispatch, SizelessPointersGetTheirNameOnly) {
  alignas(8) byte_t raw[8] {1, 2, 3, 4, 5, 6, 7, 8};
  EXPECT_EQ(run(static_cast<const void*>(raw), 8), expect(raw, 8, "const void"));
  EXPECT_EQ(run(static_cast<void*>(raw), 8), expect(raw, 8, "void"));
  EXPECT_EQ(run(static_cast<const volatile void*>(raw), 3), expect(raw, 3, "const volatile void"));
  EXPECT_EQ(run(static_cast<const std::byte*>(static_cast<const void*>(raw)), 8), expect(raw, 8, "const std::byte (8 elements)"));
}

TEST_F(Dispatch, BytePointersWithASizeAreLabelledLikeAnyOtherType) {
  byte_t raw[8] {1, 2, 3, 4, 5, 6, 7, 8};
  EXPECT_EQ(run(raw, 8), expect(raw, 8, "unsigned char (8 elements)"));
  EXPECT_EQ(run(raw, 1), expect(raw, 1, "unsigned char"));
  const char text[] {"abc"};
  EXPECT_EQ(run(text, 4), expect(text, 4, "const char (4 elements)"));
  EXPECT_EQ(run(text, 1), expect(text, 1, "const char"));
  char d {'D'};
  EXPECT_EQ(run(&d, 1), expect(&d, 1, "char"));
}

TEST_F(Dispatch, AFunctionPointerWithASize) {
  void (*fn)() {&Dispatch::TearDownTestSuite};
  const std::string text {run(fn, 4)};
  EXPECT_NE(text.find("Type void() of 4 bytes"), std::string::npos) << text;
  EXPECT_EQ(tokensOf(text).size(), 4u);
  EXPECT_NE(text.find("starts at: 0x" + hexOf(reinterpret_cast<uptr_t>(fn)) + "\n"), std::string::npos);
}

TEST_F(Dispatch, AnIncompletePointerWithASize) {
  int x {0x7777};
  auto* p {reinterpret_cast<Incomplete*>(&x)};
  EXPECT_EQ(run(p, 4), expect(&x, 4, "(anonymous namespace)::Incomplete"));
}

TEST_F(Dispatch, PointerToVolatileWithASize) {
  volatile int v[2] {1, 2};
  const std::string text {run(v, sizeof v)};
  EXPECT_NE(text.find("Type volatile int (2 elements) of 8 bytes"), std::string::npos) << text;
}

TEST_F(Dispatch, PointerToAnArrayTypeWithASize) {
  int a[2][3] {};
  EXPECT_NE(run(&a, sizeof a).find("Type int [2][3] of 24 bytes"), std::string::npos);
  EXPECT_NE(run(a, 3 * sizeof(int)).find("Type int [3] of 12 bytes"), std::string::npos);  // a is an int(*)[3]
}

TEST_F(Dispatch, ThePointerSizeFormIsAnExactSizeForAnObjectToo) {
  Plain p {1, 2};
  EXPECT_EQ(run(&p, sizeof p), run(&p));
}

TEST_F(Dispatch, TheBasicFormTakesALabel) {
  int x {1};
  std::ostringstream os;
  md::dumpMemory(&x, sizeof x, "mine", os);
  EXPECT_EQ(os.str(), expect(&x, 4, "mine"));
  std::ostringstream plain;
  md::dumpMemory(&x, sizeof x, "", plain);
  EXPECT_EQ(plain.str(), expect(&x, 4, ""));
}

TEST_F(Dispatch, ReturnValues) {
  int x {1};
  std::ostringstream os;
  EXPECT_TRUE(md::dumpMemory(&x, os));
  EXPECT_TRUE(md::dumpMemory(x, os));
  EXPECT_TRUE(md::dumpMemory(&x, 4, os));
  EXPECT_FALSE(md::dumpMemory(static_cast<int*>(nullptr), os));
  EXPECT_FALSE(md::dumpMemory(std::vector<int>{}, os));
  std::vector<int> v {1};
  EXPECT_TRUE(md::dumpMemory(v, os));
  EXPECT_TRUE(md::dumpMemory("abc", os));
  const char* c {"abc"};
  EXPECT_TRUE(md::dumpMemory(c, os));
  EXPECT_FALSE(md::dumpMemory(static_cast<const char*>(nullptr), os));
  EXPECT_TRUE(md::dumpMemory(std::make_unique<int>(1), os));
}

TEST_F(Dispatch, TheStreamArgumentIsOptionalEverywhere) {
  std::ostringstream captured;
  auto* old {std::cout.rdbuf(captured.rdbuf())};
  int x {1};
  int* p {&x};
  const char* c {"s"};
  std::vector<int> v {1};
  auto u {std::make_unique<int>(2)};
  md::dumpMemory(p);
  md::dumpMemory(x);
  md::dumpMemory(c);
  md::dumpMemory(v);
  md::dumpMemory(u);
  md::dumpMemory(p, 4);
  md::dumpMemory(static_cast<const void*>(p), 4);
  md::dumpMemory(static_cast<const void*>(p), 4, "label");
  std::cout.rdbuf(old);
  const std::string text {captured.str()};
  std::size_t count {0};
  for (std::size_t at {text.find("[memDump:dumpMemory]---")}; at != std::string::npos; at = text.find("[memDump:dumpMemory]---", at + 1)) {
    ++count;
  }
  EXPECT_EQ(count, 8u);
}
}  // namespace
