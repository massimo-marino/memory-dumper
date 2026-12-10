//
// test_lifetime.cpp
//
// Dumps before main() and after it, from the constructors and destructors of static objects
//
#include "support.h"

#ifndef MEMDUMP_TEST_LIFETIME_HELPER
#error "MEMDUMP_TEST_LIFETIME_HELPER must name the helper program (tests/CMakeLists.txt)"
#endif

namespace {
using namespace mdt;

std::string runHelper(int& status) {
  std::string output;
  FILE* pipe {::popen(MEMDUMP_TEST_LIFETIME_HELPER " 2>&1", "r")};
  if (pipe == nullptr) {
    status = -1;
    return output;
  }
  char buffer[4096];
  for (std::size_t n; (n = std::fread(buffer, 1, sizeof buffer, pipe)) > 0;) {
    output.append(buffer, n);
  }
  status = ::pclose(pipe);
  return output;
}

TEST(Lifetime, DumpsFromStaticConstructorsAndDestructorsWork) {
  int status {0};
  const std::string text {runHelper(status)};
  ASSERT_EQ(status, 0) << text;
  for (const char* expected : {"BEFORE-MAIN", "IN-MAIN", "AT-EXIT",
                               "Type (anonymous namespace)::OnlyBeforeMain of 4 bytes", "Type (anonymous namespace)::InBoth of 4 bytes",
                               "Type (anonymous namespace)::OnlyInDestructor of 4 bytes", "Type std::vector<int> (2 elements) of 8 bytes",
                               "Type std::basic_string<char> (5 elements) of 5 bytes", "Type const char [5] of 5 bytes",
                               }) {
    EXPECT_NE(text.find(expected), std::string::npos) << expected << "\n" << text;
  }
  EXPECT_TRUE(showsBytes(text, "04 00 00 00 05 00 00 00")) << text;  // the vector
  EXPECT_TRUE(showsBytes(text, "6C 61 74 65 00")) << text;           // "late"
  EXPECT_TRUE(showsBytes(text, "65 61 72 6C 79")) << text;           // "early"
}

TEST(Lifetime, ThePipeIsNotATerminalSoThereAreNoColours) {
  int status {0};
  const std::string text {runHelper(status)};
  EXPECT_NE(text.find("colour=0"), std::string::npos) << text;
  EXPECT_EQ(text.find('\033'), std::string::npos);
}

TEST(Lifetime, TheOrderIsConstructorsMainDestructors) {
  int status {0};
  const std::string text {runHelper(status)};
  const auto before {text.find("BEFORE-MAIN")};
  const auto inMain {text.find("IN-MAIN")};
  const auto atExit {text.find("AT-EXIT")};
  ASSERT_NE(before, std::string::npos);
  EXPECT_LT(before, inMain);
  EXPECT_LT(inMain, atExit);
}
}  // namespace
