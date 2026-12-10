//
// test_odr.cpp
//
// The same type, complete in one file and incomplete in another, gets the right label in both,
// in whatever order they are called
//
#include "support.h"
#include "odr.h"

namespace {
using namespace mdt;

TEST(Odr, TheIncompleteTypeGetsItsNameOnly) {
  alignas(8) byte_t data[16] {1, 2, 3, 4, 5, 6, 7, 8};
  const std::string text {dumpOpaqueWhereItIsIncomplete(data, 8)};
  EXPECT_NE(text.find("Type const Opaque of 8 bytes"), std::string::npos) << text;
  const std::string sixteen {dumpOpaqueWhereItIsIncomplete(data, 16)};
  EXPECT_NE(sixteen.find("Type const Opaque of 16 bytes"), std::string::npos) << sixteen;  // no "(2 elements)": the size is not known
  EXPECT_EQ(sixteen.find("elements"), std::string::npos);
}

TEST(Odr, TheCompleteTypeGetsItsSize) {
  alignas(8) byte_t data[16] {1, 2, 3, 4, 5, 6, 7, 8};
  EXPECT_NE(dumpOpaqueWhereItIsComplete(data, 8).find("Type const Opaque of 8 bytes"), std::string::npos);
  EXPECT_NE(dumpOpaqueWhereItIsComplete(data, 16).find("Type const Opaque (2 elements) of 16 bytes"), std::string::npos);
  const std::string odd {dumpOpaqueWhereItIsComplete(data, 5)};
  EXPECT_EQ(odd.find("Type"), std::string::npos);
}

TEST(Odr, TheOrderOfTheCallsDoesNotMatter) {
  alignas(8) byte_t data[16] {};
  for (int round {0}; round < 3; ++round) {
    EXPECT_NE(dumpOpaqueWhereItIsComplete(data, 16).find("(2 elements)"), std::string::npos) << round;
    EXPECT_EQ(dumpOpaqueWhereItIsIncomplete(data, 16).find("(2 elements)"), std::string::npos) << round;
    EXPECT_EQ(dumpOpaqueWhereItIsIncomplete(data, 16).find("Type const Opaque of 16 bytes") == std::string::npos, false) << round;
  }
}
}  // namespace
