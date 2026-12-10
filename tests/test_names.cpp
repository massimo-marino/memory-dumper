//
// test_names.cpp
//
// The names of the types: normalizeTypeName() and what it is made of, and the name of each kind
// of type as the dump labels print it. The expected text is the same for GCC and Clang
//
#include "support.h"

#include <array>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <variant>
#include <vector>

// The types are in the global namespace, so that their names are not prefixed by the anonymous
// namespace of this file: the tests say what the names are, nothing more
struct S {};
class C {};
union U { int a; };
enum E { e1 };
enum class EC : char { a };
namespace { struct Anon {}; }
namespace ns {
struct In {};
template <class T> struct Tpl {};
namespace inl { struct Deep {}; }
}  // namespace ns
template <int N> struct Num {};
template <class...> struct Pack {};
struct Virt { virtual ~Virt() = default; };
template <class T> struct Wrap {};

namespace {
using namespace mdt;
using memDump::detail::normalizeTypeName;
using memDump::detail::normalizedTypeName;

#define EXPECT_NAME(expected, ...) EXPECT_EQ((normalizedTypeName<__VA_ARGS__>()), expected)

////////////////////////////////////////////////////////////////////////////////
TEST(TypeNames, ArithmeticTypes) {
  EXPECT_NAME("int", int);
  EXPECT_NAME("char", char);
  EXPECT_NAME("signed char", signed char);
  EXPECT_NAME("unsigned char", unsigned char);
  EXPECT_NAME("wchar_t", wchar_t);
  EXPECT_NAME("char8_t", char8_t);
  EXPECT_NAME("char16_t", char16_t);
  EXPECT_NAME("char32_t", char32_t);
  EXPECT_NAME("bool", bool);
  EXPECT_NAME("short", short);
  EXPECT_NAME("unsigned short", unsigned short);
  EXPECT_NAME("unsigned int", unsigned int);
  EXPECT_NAME("long", long);
  EXPECT_NAME("unsigned long", unsigned long);
  EXPECT_NAME("long long", long long);
  EXPECT_NAME("unsigned long long", unsigned long long);
  EXPECT_NAME("float", float);
  EXPECT_NAME("double", double);
  EXPECT_NAME("long double", long double);
  __extension__ typedef __int128 Int128;
  __extension__ typedef unsigned __int128 UInt128;
  EXPECT_NAME("__int128", Int128);
  EXPECT_NAME("unsigned __int128", UInt128);
}

TEST(TypeNames, SpecialTypes) {
  EXPECT_NAME("void", void);
  EXPECT_NAME("std::byte", std::byte);
  EXPECT_NAME("std::nullptr_t", std::nullptr_t);
}

TEST(TypeNames, Qualifiers) {
  EXPECT_NAME("const int", const int);
  EXPECT_NAME("volatile int", volatile int);
  EXPECT_NAME("const volatile int", const volatile int);
}

TEST(TypeNames, Pointers) {
  EXPECT_NAME("int*", int*);
  EXPECT_NAME("const int*", const int*);
  EXPECT_NAME("int* const", int* const);
  EXPECT_NAME("const int* const", const int* const);
  EXPECT_NAME("int**", int**);
  EXPECT_NAME("void*", void*);
  EXPECT_NAME("const void*", const void*);
  EXPECT_NAME("(anonymous namespace)::Anon*", Anon*);
}

TEST(TypeNames, References) {
  EXPECT_NAME("int&", int&);
  EXPECT_NAME("const int&", const int&);
  EXPECT_NAME("int&&", int&&);
}

TEST(TypeNames, Arrays) {
  EXPECT_NAME("int [4]", int[4]);
  EXPECT_NAME("const char [13]", const char[13]);
  EXPECT_NAME("int [2][3]", int[2][3]);
  EXPECT_NAME("int (*)[4]", int(*)[4]);
  EXPECT_NAME("int (&)[4]", int(&)[4]);
  EXPECT_NAME("int* [3]", int*[3]);
}

TEST(TypeNames, FunctionTypes) {
  EXPECT_NAME("void()", void());
  EXPECT_NAME("int(int)", int(int));
  EXPECT_NAME("int (*)(int)", int(*)(int));
  EXPECT_NAME("int (&)(int, char)", int(&)(int, char));
  EXPECT_NAME("void (*)()", void(*)());
  EXPECT_NAME("int (*)(int (*)(int))", int(*)(int(*)(int)));
}

TEST(TypeNames, MemberPointers) {
  EXPECT_NAME("int S::*", int S::*);
  EXPECT_NAME("int (S::*)(int)", int (S::*)(int));
  EXPECT_NAME("int (S::*)(int) const", int (S::*)(int) const);
}

TEST(TypeNames, ClassesAndEnums) {
  EXPECT_NAME("S", S);
  EXPECT_NAME("C", C);
  EXPECT_NAME("U", U);
  EXPECT_NAME("E", E);
  EXPECT_NAME("EC", EC);
  EXPECT_NAME("Virt", Virt);
}

TEST(TypeNames, NamespacesAreKept) {
  EXPECT_NAME("ns::In", ns::In);
  EXPECT_NAME("ns::inl::Deep", ns::inl::Deep);
  EXPECT_NAME("ns::Tpl<int>", ns::Tpl<int>);
}

TEST(TypeNames, AnonymousNamespaceIsSpelledTheSameWayByBothCompilers) {
  EXPECT_NAME("(anonymous namespace)::Anon", Anon);
  EXPECT_NAME("ns::Tpl<(anonymous namespace)::Anon>", ns::Tpl<Anon>);
}

TEST(TypeNames, Templates) {
  EXPECT_NAME("Num<3>", Num<3>);
  EXPECT_NAME("Pack<>", Pack<>);
  EXPECT_NAME("Pack<int, char>", Pack<int, char>);
  EXPECT_NAME("Wrap<Wrap<int>>", Wrap<Wrap<int>>);
  EXPECT_NAME("Wrap<Wrap<Wrap<int>>>", Wrap<Wrap<Wrap<int>>>);
  EXPECT_NAME("Wrap<int*>", Wrap<int*>);
  EXPECT_NAME("Wrap<const char* const*>", Wrap<const char* const*>);
  EXPECT_NAME("Wrap<int (*)(int)>", Wrap<int(*)(int)>);
  EXPECT_NAME("Wrap<int [4]>", Wrap<int[4]>);
}

TEST(TypeNames, TheStandardLibraryHasNoInlineNamespaces) {
  EXPECT_NAME("std::basic_string<char>", std::string);
  EXPECT_NAME("std::basic_string<wchar_t>", std::wstring);
  EXPECT_NAME("std::basic_string<char8_t>", std::u8string);
  EXPECT_NAME("std::basic_string_view<char>", std::string_view);
  EXPECT_NAME("std::vector<int>", std::vector<int>);
  EXPECT_NAME("std::vector<std::vector<int>>", std::vector<std::vector<int>>);
  EXPECT_NAME("std::vector<std::basic_string<char>>", std::vector<std::string>);
  EXPECT_NAME("std::map<int, std::basic_string<char>>", std::map<int, std::string>);
  EXPECT_NAME("std::list<int>", std::list<int>);
  EXPECT_NAME("std::array<int, 3>", std::array<int, 3>);
  EXPECT_NAME("std::array<std::byte, 10>", std::array<std::byte, 10>);
  EXPECT_NAME("std::unique_ptr<int>", std::unique_ptr<int>);
  EXPECT_NAME("std::shared_ptr<S>", std::shared_ptr<S>);
  EXPECT_NAME("std::pair<int, char>", std::pair<int, char>);
  EXPECT_NAME("std::tuple<int, char, S>", std::tuple<int, char, S>);
  EXPECT_NAME("std::optional<int>", std::optional<int>);
  EXPECT_NAME("std::variant<int, char>", std::variant<int, char>);
  EXPECT_NAME("std::span<int>", std::span<int>);
  EXPECT_NAME("std::span<const int, 4>", std::span<const int, 4>);
  EXPECT_NAME("std::function<void(int)>", std::function<void(int)>);
  EXPECT_NAME("const std::vector<const char*>&", const std::vector<const char*>&);
  EXPECT_NAME("std::allocator<int>", std::allocator<int>);
}

TEST(TypeNames, AliasesAreResolved) {
  using Alias = std::vector<int>;
  EXPECT_NAME("std::vector<int>", Alias);
  EXPECT_NAME("int", std::vector<int>::value_type);
  EXPECT_NAME("unsigned long", std::size_t);
  EXPECT_NAME("unsigned char", memDump::byte_t);
}

TEST(TypeNames, LocalTypesAndLambdasHaveANameThatDoesNotCrash) {
  struct Local {};
  const auto lambda = [] {};
  const std::string local {normalizedTypeName<Local>()};
  EXPECT_NE(local.find("Local"), std::string::npos);
  EXPECT_FALSE(normalizedTypeName<decltype(lambda)>().empty());
}

TEST(TypeNames, TheNameIsBuiltOnceAndKept) {
  const std::string& first {normalizedTypeName<std::vector<int>>()};
  const std::string& second {normalizedTypeName<std::vector<int>>()};
  EXPECT_EQ(&first, &second);
  EXPECT_NE(&normalizedTypeName<int>(), &normalizedTypeName<const int>());
}

TEST(TypeNames, DifferentTypesHaveDifferentNames) {
  EXPECT_NE(normalizedTypeName<int>(), normalizedTypeName<const int>());
  EXPECT_NE(normalizedTypeName<int*>(), normalizedTypeName<int&>());
  EXPECT_NE(normalizedTypeName<int[4]>(), normalizedTypeName<int[5]>());
  EXPECT_NE(normalizedTypeName<ns::Tpl<int>>(), normalizedTypeName<ns::Tpl<long>>());
}

TEST(TypeNames, TypeNameIsAConstantExpression) {
  constexpr std::string_view name {memDump::detail::typeName<const int*>()};
  static_assert(!name.empty());
  EXPECT_EQ(normalizeTypeName(name), "const int*");  // the raw spelling is "const int *" for Clang
}

TEST(TypeNames, TypeNameIsTheNameAsTheCompilerSpellsIt) {
  // GCC and Clang spell some names differently: this is what normalizeTypeName() is for
  EXPECT_EQ(memDump::detail::typeName<int>(), "int");
  EXPECT_EQ(memDump::detail::typeName<S>(), "S");
  EXPECT_EQ(memDump::detail::typeName<ns::In>(), "ns::In");
  EXPECT_EQ(normalizeTypeName(memDump::detail::typeName<int[4]>()), "int [4]");  // an array: the name goes up to the last ']' ("int[4]" for Clang)
}

////////////////////////////////////////////////////////////////////////////////
// normalizeTypeName() on text: what the compilers may say, and odd text
TEST(NormalizeTypeName, EmptyAndTrivialText) {
  EXPECT_EQ(normalizeTypeName(""), "");
  EXPECT_EQ(normalizeTypeName("int"), "int");
  EXPECT_EQ(normalizeTypeName(" "), " ");
  EXPECT_EQ(normalizeTypeName("x"), "x");
}

TEST(NormalizeTypeName, AnonymousNamespace) {
  EXPECT_EQ(normalizeTypeName("{anonymous}::X"), "(anonymous namespace)::X");
  EXPECT_EQ(normalizeTypeName("ns::{anonymous}::X"), "ns::(anonymous namespace)::X");
  EXPECT_EQ(normalizeTypeName("{anonymous}::A<{anonymous}::B>"), "(anonymous namespace)::A<(anonymous namespace)::B>");
  EXPECT_EQ(normalizeTypeName("(anonymous namespace)::X"), "(anonymous namespace)::X");  // Clang's own
  EXPECT_EQ(normalizeTypeName("{anonymous}"), "(anonymous namespace)");
}

TEST(NormalizeTypeName, InlineNamespacesOfTheStandardLibrary) {
  EXPECT_EQ(normalizeTypeName("std::__cxx11::basic_string<char>"), "std::basic_string<char>");
  EXPECT_EQ(normalizeTypeName("std::__1::vector<int>"), "std::vector<int>");
  EXPECT_EQ(normalizeTypeName("std::__cxx11::list<std::__cxx11::list<int>>"), "std::list<std::list<int>>");
  EXPECT_EQ(normalizeTypeName("__1::X"), "X");
  EXPECT_EQ(normalizeTypeName("__cxx11::X"), "X");
  EXPECT_EQ(normalizeTypeName("__1::__1::X"), "X");
}

TEST(NormalizeTypeName, InlineNamespaceSpellingsThatAreNotTheStandardOnesAreKept) {
  EXPECT_EQ(normalizeTypeName("lib__1::X"), "lib__1::X");
  EXPECT_EQ(normalizeTypeName("my__cxx11::X"), "my__cxx11::X");
  EXPECT_EQ(normalizeTypeName("a_1__1::X"), "a_1__1::X");
  EXPECT_EQ(normalizeTypeName("__1_::X"), "__1_::X");
  EXPECT_EQ(normalizeTypeName("__12::X"), "__12::X");
}

TEST(NormalizeTypeName, SpaceBetweenClosingAngleBrackets) {
  EXPECT_EQ(normalizeTypeName("A<B<int> >"), "A<B<int>>");
  EXPECT_EQ(normalizeTypeName("A<B<C<int> > >"), "A<B<C<int>>>");
  EXPECT_EQ(normalizeTypeName("A<B<C<D<int> > > >"), "A<B<C<D<int>>>>");
  EXPECT_EQ(normalizeTypeName("A<B<int>>"), "A<B<int>>");
  EXPECT_EQ(normalizeTypeName("A<B<int> > >"), "A<B<int>>>");
  EXPECT_EQ(normalizeTypeName("> >"), ">>");
  EXPECT_EQ(normalizeTypeName("> > >"), ">>>");
  EXPECT_EQ(normalizeTypeName("> > > >"), ">>>>");
}

TEST(NormalizeTypeName, IntegerTypesAsGccSpellsThem) {
  EXPECT_EQ(normalizeTypeName("long unsigned int"), "unsigned long");
  EXPECT_EQ(normalizeTypeName("long long unsigned int"), "unsigned long long");
  EXPECT_EQ(normalizeTypeName("long long int"), "long long");
  EXPECT_EQ(normalizeTypeName("short unsigned int"), "unsigned short");
  EXPECT_EQ(normalizeTypeName("long int"), "long");
  EXPECT_EQ(normalizeTypeName("short int"), "short");
  EXPECT_EQ(normalizeTypeName("__int128 unsigned"), "unsigned __int128");
  EXPECT_EQ(normalizeTypeName("const long unsigned int*"), "const unsigned long*");
  EXPECT_EQ(normalizeTypeName("std::vector<long unsigned int>"), "std::vector<unsigned long>");
  EXPECT_EQ(normalizeTypeName("A<long int, short int>"), "A<long, short>");
}

TEST(NormalizeTypeName, IntegerSpellingsAreOnlyReplacedAsWholeWords) {
  EXPECT_EQ(normalizeTypeName("mylong int"), "mylong int");
  EXPECT_EQ(normalizeTypeName("long integer"), "long integer");
  EXPECT_EQ(normalizeTypeName("my_long int"), "my_long int");
  EXPECT_EQ(normalizeTypeName("long int_t"), "long int_t");
  EXPECT_EQ(normalizeTypeName("a::long int"), "a::long");  // a name cannot be "long", and ':' ends a word
}

TEST(NormalizeTypeName, SpacesAroundPointersAndReferences) {
  EXPECT_EQ(normalizeTypeName("int *"), "int*");
  EXPECT_EQ(normalizeTypeName("int &"), "int&");
  EXPECT_EQ(normalizeTypeName("int &&"), "int&&");
  EXPECT_EQ(normalizeTypeName("int * const"), "int* const");
  EXPECT_EQ(normalizeTypeName("int *const"), "int* const");
  EXPECT_EQ(normalizeTypeName("int*const"), "int* const");
  EXPECT_EQ(normalizeTypeName("const char * const *"), "const char* const*");
  EXPECT_EQ(normalizeTypeName("int **"), "int**");
  EXPECT_EQ(normalizeTypeName("int * *"), "int**");
}

TEST(NormalizeTypeName, SpaceBeforeTheBracketOfAnArray) {
  EXPECT_EQ(normalizeTypeName("int[4]"), "int [4]");
  EXPECT_EQ(normalizeTypeName("int [4]"), "int [4]");
  EXPECT_EQ(normalizeTypeName("int[2][3]"), "int [2][3]");
  EXPECT_EQ(normalizeTypeName("int *[3]"), "int* [3]");
  EXPECT_EQ(normalizeTypeName("int (*)[4]"), "int (*)[4]");
  EXPECT_EQ(normalizeTypeName("[4]"), "[4]");
  EXPECT_EQ(normalizeTypeName("A<int[4]>"), "A<int [4]>");
}

TEST(NormalizeTypeName, ParametersOfFunctionTypes) {
  EXPECT_EQ(normalizeTypeName("int (int)"), "int(int)");
  EXPECT_EQ(normalizeTypeName("void ()"), "void()");
  EXPECT_EQ(normalizeTypeName("int (int, char)"), "int(int, char)");
  EXPECT_EQ(normalizeTypeName("int(int)"), "int(int)");
}

TEST(NormalizeTypeName, DeclaratorsKeepTheirSpace) {
  EXPECT_EQ(normalizeTypeName("int (*)(int)"), "int (*)(int)");
  EXPECT_EQ(normalizeTypeName("int (&)(int)"), "int (&)(int)");
  EXPECT_EQ(normalizeTypeName("int (S::*)(int)"), "int (S::*)(int)");
  EXPECT_EQ(normalizeTypeName("int (S::&)(int)"), "int (S::&)(int)");
  EXPECT_EQ(normalizeTypeName("void (anonymous namespace)::f"), "void (anonymous namespace)::f");
  EXPECT_EQ(normalizeTypeName("X (lambda at file.cpp:3:4)"), "X (lambda at file.cpp:3:4)");
  EXPECT_EQ(normalizeTypeName("X (unnamed struct at file.cpp:3:4)"), "X (unnamed struct at file.cpp:3:4)");
}

TEST(NormalizeTypeName, ParenthesesThatAreNotBalancedDoNotCrash) {
  EXPECT_EQ(normalizeTypeName("("), "(");
  EXPECT_EQ(normalizeTypeName(" ("), "(");  // no space before a parenthesis that opens a parameter list
  EXPECT_EQ(normalizeTypeName("int ("), "int(");
  EXPECT_EQ(normalizeTypeName("int (*"), "int (*");
  EXPECT_EQ(normalizeTypeName("int ((("), "int(((");
  EXPECT_EQ(normalizeTypeName(")"), ")");
  EXPECT_EQ(normalizeTypeName("int )("), "int )(");
  EXPECT_EQ(normalizeTypeName("int (()"), "int(()");
}

TEST(NormalizeTypeName, TrailingAndLeadingSpecials) {
  EXPECT_EQ(normalizeTypeName("*"), "*");
  EXPECT_EQ(normalizeTypeName("&"), "&");
  EXPECT_EQ(normalizeTypeName("a *"), "a*");
  EXPECT_EQ(normalizeTypeName("[]"), "[]");
  EXPECT_EQ(normalizeTypeName("a[]"), "a []");
  EXPECT_EQ(normalizeTypeName("a "), "a ");
  EXPECT_EQ(normalizeTypeName(" a"), " a");
}

TEST(NormalizeTypeName, IsIdempotent) {
  const char* const samples[] {
      "std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> >",
      "long unsigned int", "int (*)(int)", "int (&)[4]", "A<B<C<int> > >", "const char * const *",
      "{anonymous}::X", "int[2][3]", "std::vector<long long unsigned int>", "int *[3]"};
  for (const char* sample : samples) {
    const std::string once {normalizeTypeName(sample)};
    EXPECT_EQ(normalizeTypeName(once), once) << sample;
  }
}

TEST(NormalizeTypeName, LongTextIsHandled) {
  std::string name;
  for (int i {0}; i < 2000; ++i) {
    name += "Wrap<";
  }
  name += "int";
  for (int i {0}; i < 2000; ++i) {
    name += "> ";
  }
  const std::string result {normalizeTypeName(name)};
  EXPECT_EQ(result.size(), 2000u * 5 + 3 + 2000u + 1);  // "> >" became ">>", and one space is left at the end
  EXPECT_EQ(result.substr(0, 10), "Wrap<Wrap<");
}

////////////////////////////////////////////////////////////////////////////////
// The pieces
TEST(NameHelpers, IsWordChar) {
  for (int c {0}; c < 256; ++c) {
    const bool expected {(c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'};
    EXPECT_EQ(memDump::detail::isWordChar(static_cast<char>(c)), expected) << c;
  }
}

TEST(NameHelpers, ReplaceWord) {
  using memDump::detail::replaceWord;
  const auto run = [] (std::string text, std::string_view from, std::string_view to) {
    replaceWord(text, from, to);
    return text;
  };
  EXPECT_EQ(run("", "a", "b"), "");
  EXPECT_EQ(run("a", "a", "b"), "b");
  EXPECT_EQ(run("a a a", "a", "b"), "b b b");
  EXPECT_EQ(run("ab a ba", "a", "b"), "ab b ba");
  EXPECT_EQ(run("a_ _a a1", "a", "b"), "a_ _a a1");
  EXPECT_EQ(run("x::a::y", "a", "b"), "x::b::y");
  EXPECT_EQ(run("a", "a", ""), "");
  EXPECT_EQ(run("aa", "a", ""), "aa");  // neither is a whole word
  EXPECT_EQ(run("a a", "a", ""), " ");
  EXPECT_EQ(run("a a", "a", "aa"), "aa aa");  // the replacement is not looked at again
  EXPECT_EQ(run("a", "a", "a"), "a");
  EXPECT_EQ(run("x__1::", "__1::", ""), "x__1::");
  EXPECT_EQ(run("::__1::x", "__1::", ""), "::x");
  EXPECT_EQ(run("__1::", "__1::", ""), "");
  EXPECT_EQ(run("abc", "abcd", "x"), "abc");  // longer than the text
}

TEST(NameHelpers, ReplaceAll) {
  using memDump::detail::replaceAll;
  const auto run = [] (std::string text, std::string_view from, std::string_view to) {
    replaceAll(text, from, to);
    return text;
  };
  EXPECT_EQ(run("", "a", "b"), "");
  EXPECT_EQ(run("aaa", "a", "b"), "bbb");
  EXPECT_EQ(run("abab", "ab", "x"), "xx");
  EXPECT_EQ(run("abab", "ab", ""), "");
  EXPECT_EQ(run("a", "a", "aa"), "aa");  // the replacement is not looked at again
  EXPECT_EQ(run("aaa", "a", "aa"), "aaaaaa");
  EXPECT_EQ(run("> > >", "> >", ">>"), ">>>");  // a new match made by a replacement
  EXPECT_EQ(run("x", "yy", "z"), "x");
}

TEST(NameHelpers, OpensDeclarator) {
  using memDump::detail::opensDeclarator;
  EXPECT_TRUE(opensDeclarator("int (*)(int)", 4));
  EXPECT_TRUE(opensDeclarator("int (&)(int)", 4));
  EXPECT_TRUE(opensDeclarator("int (S::*)(int)", 4));
  EXPECT_TRUE(opensDeclarator("int (anonymous namespace)::X", 4));
  EXPECT_TRUE(opensDeclarator("(lambda at x)", 0));
  EXPECT_TRUE(opensDeclarator("(unnamed struct at x)", 0));
  EXPECT_FALSE(opensDeclarator("int (int)", 4));
  EXPECT_FALSE(opensDeclarator("void ()", 5));
  EXPECT_FALSE(opensDeclarator("int (char, int)", 4));
  EXPECT_FALSE(opensDeclarator("int (", 4));
  EXPECT_TRUE(opensDeclarator("int (*", 4));  // no closing parenthesis: the text up to the end is looked at
  EXPECT_FALSE(opensDeclarator("int ((int))", 4));
}
}  // namespace
