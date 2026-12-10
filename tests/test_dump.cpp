//
// test_dump.cpp
//
// dumpMemory(const void*, size, label, os): the text of a dump, byte for byte, against the
// reference formatter of support.h; the limits; the memory that cannot be read; the streams
//
#include "support.h"

#include <random>

namespace {
using namespace mdt;
using memDump::detail::ReadMode;

class Dump : public StateFixture {
protected:
  // What the library writes for the bytes at 'ptr'
  static std::string dumpOf(const void* ptr, std::size_t size, std::string_view label = "") {
    std::ostringstream os;
    memDump::dumpMemory(ptr, size, label, os);
    return os.str();
  }
  static Expected expectation(const void* ptr, std::size_t size, std::string label = "") {
    Expected e;
    e.start = reinterpret_cast<uptr_t>(ptr);
    e.declaredSize = size;
    e.label = std::move(label);
    e.bytes = bytesAt(ptr, size);
    return e;
  }
};

////////////////////////////////////////////////////////////////////////////////
// The layout
TEST_F(Dump, ExactTextOfALineAlignedDump) {
  alignas(16) static const byte_t data[16] {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                                            0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0xFF};
  const std::string a {hexOf(reinterpret_cast<uptr_t>(data), 16)};
  const std::string expected {
      "[memDump:dumpMemory]---------------------------------------------------\n"
      "16 bytes - Memory to dump starts at: 0x" + hexOf(reinterpret_cast<uptr_t>(data)) + "\n"
      "\n"
      "                      0  1  2  3   4  5  6  7   8  9  A  B   C  D  E  F\n"
      "0x" + a + ": <00 01 02 03  04 05 06 07  08 09 0A 0B  0C 0D 0E FF>\n"
      "-----------------------------------------------------------------------\n"};
  EXPECT_EQ(dumpOf(data, 16), expected);
}

TEST_F(Dump, ExactTextWithALabel) {
  alignas(16) static const byte_t data[4] {0xDE, 0xAD, 0xBE, 0xEF};
  const std::string text {dumpOf(data, 4, "uint32_t")};
  EXPECT_NE(text.find("\nType uint32_t of 4 bytes - Memory to dump starts at: 0x"), std::string::npos) << text;
  EXPECT_EQ(text.find("[memDump:dumpMemory]---"), 0u);
  EXPECT_NE(text.find(": <DE AD BE EF>\n"), std::string::npos);
}

TEST_F(Dump, TheRuleIsAsWideAsAFullLine) {
  alignas(16) static const byte_t data[16] {};
  const std::string text {dumpOf(data, 16)};
  std::istringstream lines {text};
  std::string line;
  std::getline(lines, line);
  EXPECT_EQ(line.size(), 71u);  // the tag and the dashes
  std::size_t longest {0};
  while (std::getline(lines, line)) {
    if (line.rfind("0x", 0) == 0) {  // a line of data
      longest = std::max(longest, line.size());
    }
  }
  // A full line of data is as wide as the rule; the '>' that closes the dump is one more
  EXPECT_EQ(longest, 71u + 1);
  EXPECT_EQ(text.substr(text.size() - 72), std::string(71, '-') + "\n");
}

TEST_F(Dump, EveryStartAndEverySizeAgainstTheReference) {
  Mapping m {{true, true}};
  for (std::size_t offset {0}; offset < 40; ++offset) {      // every position in the line, and two lines
    for (std::size_t size {1}; size <= 70; ++size) {          // up to more than four lines
      const Expected e {expectation(m.at(offset), size)};
      ASSERT_EQ(dumpOf(m.at(offset), size), reference(e)) << "offset " << offset << " size " << size;
    }
  }
}

TEST_F(Dump, EveryStartAgainstTheReferenceInTheOtherModes) {
  Mapping m {{true, true}};
  for (const auto mode : allReadModes) {
    memDump::detail::readMode = mode;
    for (std::size_t offset {0}; offset < 20; ++offset) {
      for (const std::size_t size : {1u, 7u, 16u, 17u, 33u}) {
        Expected e {expectation(m.at(offset), size)};
        if (mode == ReadMode::Unchecked) {
          e.notes.push_back("memory cannot be probed here: the bytes were read unchecked");
        }
        ASSERT_EQ(dumpOf(m.at(offset), size), reference(e)) << name(mode) << " offset " << offset << " size " << size;
      }
    }
  }
}

TEST_F(Dump, OnlyTheRequestedBytesAreShown) {
  // the bytes around the range are different from the bytes in it, and none of them is shown
  Mapping m {{true}};
  const std::string text {dumpOf(m.at(21), 5)};
  const auto tokens {tokensOf(text)};
  ASSERT_EQ(tokens.size(), 5u);
  for (std::size_t i {0}; i < 5; ++i) {
    EXPECT_EQ(tokens[i], hexOf(Mapping::pattern(21 + i), 2));
  }
}

TEST_F(Dump, TheDumpStartsAtTheAddressGiven) {
  Mapping m {{true}};
  const std::string text {dumpOf(m.at(37), 1)};
  EXPECT_NE(text.find("starts at: 0x" + hexOf(m.addr(37)) + "\n"), std::string::npos);
  EXPECT_NE(text.find("\n0x" + hexOf(m.addr(32), 16) + ":"), std::string::npos);  // the line is aligned to 16
}

TEST_F(Dump, OneByteIsOneByte) {
  Mapping m {{true}};
  EXPECT_NE(dumpOf(m.at(0), 1).find("\n1 byte - "), std::string::npos);
  EXPECT_NE(dumpOf(m.at(0), 2).find("\n2 bytes - "), std::string::npos);
  EXPECT_NE(dumpOf(m.at(0), 1, "T").find("Type T of 1 byte - "), std::string::npos);
  EXPECT_EQ(dumpOf(m.at(0), 1).find("1 bytes"), std::string::npos);
}

TEST_F(Dump, AllByteValues) {
  alignas(16) static byte_t all[256];
  for (int i {0}; i < 256; ++i) {
    all[i] = static_cast<byte_t>(i);
  }
  EXPECT_EQ(dumpOf(all, 256), reference(expectation(all, 256)));
}

TEST_F(Dump, ReturnsTrueWhenADumpWasWritten) {
  std::ostringstream os;
  int x {0};
  EXPECT_TRUE(memDump::dumpMemory(&x, sizeof x, "", os));
  Mapping m {{false}};
  EXPECT_TRUE(memDump::dumpMemory(m.data(), 4, "", os));  // all ??: it is still a dump
}

////////////////////////////////////////////////////////////////////////////////
// The labels
TEST_F(Dump, TheLabelIsTakenAsItIs) {
  Mapping m {{true}};
  for (const std::string& label : {std::string{"x"}, std::string{"std::vector<int> (3 elements)"}, std::string{"with spaces and % and {}"},
                                  std::string(1000, 'L'), std::string{"tab\there"}, std::string{"new\nline"}}) {
    const Expected e {expectation(m.at(0), 5, label)};
    EXPECT_EQ(dumpOf(m.at(0), 5, label), reference(e)) << label.substr(0, 20);
  }
}

TEST_F(Dump, AnEmptyLabelIsNotShown) {
  Mapping m {{true}};
  EXPECT_EQ(dumpOf(m.at(0), 3, "").find("Type"), std::string::npos);
  EXPECT_EQ(dumpOf(m.at(0), 3, std::string_view{}).find("Type"), std::string::npos);
}

TEST_F(Dump, ALabelWithAnEmbeddedNulIsShownWhole) {
  Mapping m {{true}};
  const std::string label {"ab\0cd", 5};
  const std::string text {dumpOf(m.at(0), 3, label)};
  EXPECT_NE(text.find(std::string{"Type ab\0cd of 3 bytes", 21}), std::string::npos);
}

////////////////////////////////////////////////////////////////////////////////
// Nothing to dump
TEST_F(Dump, NullPointer) {
  std::ostringstream os;
  EXPECT_FALSE(memDump::dumpMemory(static_cast<const void*>(nullptr), 4, "", os));
  EXPECT_EQ(os.str(), nothing("null pointer"));
}

TEST_F(Dump, NullPointerWinsOverZeroSize) {
  std::ostringstream os;
  EXPECT_FALSE(memDump::dumpMemory(static_cast<const void*>(nullptr), 0, "", os));
  EXPECT_EQ(os.str(), nothing("null pointer"));
}

TEST_F(Dump, ZeroSize) {
  std::ostringstream os;
  int x {0};
  EXPECT_FALSE(memDump::dumpMemory(&x, 0, "label", os));
  EXPECT_EQ(os.str(), nothing("zero size"));
}

TEST_F(Dump, ARangeThatGoesPastTheEndOfTheAddressSpace) {
  const uptr_t top {std::numeric_limits<uptr_t>::max()};
  for (const auto& [start, size] : {std::pair<uptr_t, std::size_t>{top, 2}, {top - 1, 3}, {top - 15, 17}, {16, std::numeric_limits<std::size_t>::max()},
                                    {2, std::numeric_limits<std::size_t>::max()}, {top, std::numeric_limits<std::size_t>::max()},
                                    {top / 2, top / 2 + 3}}) {
    std::ostringstream os;
    EXPECT_FALSE(memDump::dumpMemory(reinterpret_cast<const void*>(start), size, "", os)) << start << " " << size;
    EXPECT_EQ(os.str(), nothing("the range goes past the end of the address space")) << start << " " << size;
  }
}

TEST_F(Dump, AHugeSizeThatDoesFitInTheAddressSpaceIsCutAtTheLimit) {
  Mapping m {{true}};
  memDump::setMaxDumpSize(100);
  const std::size_t huge {std::numeric_limits<std::size_t>::max() - m.addr()};  // ends exactly at the top
  std::ostringstream os;
  EXPECT_TRUE(memDump::dumpMemory(m.data(), huge, "", os));
  const std::string text {os.str()};
  EXPECT_NE(text.find("output truncated: 100 of " + std::to_string(huge) + " bytes shown"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size() - 0, 100u + 0);
}

TEST_F(Dump, TheLastByteOfTheAddressSpaceIsInsideTheRange) {
  // start + size - 1 == the last address: allowed (and the kernel cannot read it)
  const uptr_t top {std::numeric_limits<uptr_t>::max()};
  std::ostringstream os;
  EXPECT_TRUE(memDump::dumpMemory(reinterpret_cast<const void*>(top), 1, "", os));
  EXPECT_NE(os.str().find("<\?\?>"), std::string::npos) << os.str();
  EXPECT_NE(os.str().find("\n0x" + hexOf(top & ~uptr_t{15}, 16) + ":"), std::string::npos);
}

TEST_F(Dump, ARangeThatEndsAtTheTopOfTheAddressSpaceIsDumpedWithoutWrapping) {
  const uptr_t top {std::numeric_limits<uptr_t>::max()};
  for (const std::size_t size : {1u, 2u, 15u, 16u}) {
    Expected e;
    e.start = top - size + 1;
    e.declaredSize = size;
    e.bytes.assign(size, std::nullopt);  // kernel memory
    std::ostringstream os;
    ASSERT_TRUE(memDump::dumpMemory(reinterpret_cast<const void*>(e.start), size, "", os)) << size;
    EXPECT_EQ(os.str(), reference(e)) << size;
  }
}

TEST_F(Dump, ARangeAcrossTwoLinesAtTheTopOfTheAddressSpace) {
  const uptr_t top {std::numeric_limits<uptr_t>::max()};
  Expected e;
  e.start = top - 20;
  e.declaredSize = 21;
  e.bytes.assign(21, std::nullopt);
  std::ostringstream os;
  ASSERT_TRUE(memDump::dumpMemory(reinterpret_cast<const void*>(e.start), 21, "", os));
  EXPECT_EQ(os.str(), reference(e));
}

////////////////////////////////////////////////////////////////////////////////
// The limit
TEST_F(Dump, ASizeAtTheLimitIsNotCut) {
  Mapping m {{true, true, true}};
  memDump::setMaxDumpSize(1000);
  const std::string text {dumpOf(m.data(), 1000)};
  EXPECT_EQ(text.find("truncated"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size(), 1000u);
}

TEST_F(Dump, ASizeOverTheLimitIsCutAndSaysSo) {
  Mapping m {{true, true, true}};
  memDump::setMaxDumpSize(1000);
  Expected e {expectation(m.data(), 1001)};
  e.bytes.resize(1000);
  e.notes.push_back("output truncated: 1000 of 1001 bytes shown (the limit is set by setMaxDumpSize)");
  EXPECT_EQ(dumpOf(m.data(), 1001), reference(e));
}

TEST_F(Dump, ALimitOfOne) {
  Mapping m {{true}};
  memDump::setMaxDumpSize(1);
  Expected e {expectation(m.at(5), 9)};
  e.bytes.resize(1);
  e.notes.push_back("output truncated: 1 of 9 bytes shown (the limit is set by setMaxDumpSize)");
  EXPECT_EQ(dumpOf(m.at(5), 9), reference(e));
  EXPECT_EQ(tokensOf(dumpOf(m.at(5), 1)).size(), 1u);
}

TEST_F(Dump, TheLimitCountsFromTheStartNotFromTheLine) {
  Mapping m {{true}};
  memDump::setMaxDumpSize(20);
  for (std::size_t offset {0}; offset < 16; ++offset) {
    Expected e {expectation(m.at(offset), 25)};
    e.bytes.resize(20);
    e.notes.push_back("output truncated: 20 of 25 bytes shown (the limit is set by setMaxDumpSize)");
    ASSERT_EQ(dumpOf(m.at(offset), 25), reference(e)) << offset;
  }
}

TEST_F(Dump, ADefaultLimitCutsAWrongSize) {
  // a size of a gigabyte over memory that is there: only the first MiB is shown
  Mapping m {{true}};
  std::ostringstream os;
  EXPECT_TRUE(memDump::dumpMemory(m.data(), std::size_t{1} << 30, "", os));
  const std::string text {os.str()};
  EXPECT_LT(text.size(), 6u * 1024 * 1024);
  EXPECT_NE(text.find("output truncated: 1048576 of 1073741824 bytes shown"), std::string::npos);
  EXPECT_EQ(tokensOf(text).size(), 1024u * 1024);
}

TEST_F(Dump, TheLimitCanBeRaised) {
  Mapping m {{true, true, true}};
  memDump::setMaxDumpSize(10000);
  const std::string text {dumpOf(m.data(), 9000)};
  EXPECT_EQ(tokensOf(text).size(), 9000u);
  EXPECT_EQ(text.find("truncated"), std::string::npos);
}

TEST_F(Dump, ABigDumpIsWrittenInPieces) {
  // more than the 64 KiB of the buffer of the sink: the text is complete and in order
  std::vector<byte_t> big(200000);
  for (std::size_t i {0}; i < big.size(); ++i) {
    big[i] = static_cast<byte_t>(i * 31 + 7);
  }
  memDump::setMaxDumpSize(big.size());
  const std::string text {dumpOf(big.data(), big.size())};
  const auto tokens {tokensOf(text)};
  ASSERT_EQ(tokens.size(), big.size());
  for (std::size_t i {0}; i < big.size(); ++i) {
    ASSERT_EQ(tokens[i], hexOf(big[i], 2)) << i;
  }
}

////////////////////////////////////////////////////////////////////////////////
// Memory that cannot be read
TEST_F(Dump, AnUnreadableRangeIsAllQuestionMarks) {
  Mapping m {{false, false}};
  Expected e;
  e.start = m.addr(21);
  e.declaredSize = 30;
  e.bytes.assign(30, std::nullopt);
  EXPECT_EQ(dumpOf(m.at(21), 30), reference(e));
}

TEST_F(Dump, ARangeThatLeavesReadableMemoryShowsQuestionMarksFromThere) {
  EdgeMapping m;
  for (const std::size_t before : {1u, 2u, 15u, 16u, 17u, 100u}) {
    for (const std::size_t after : {1u, 2u, 15u, 16u, 17u, 100u}) {
      Expected e;
      e.start = m.addr(m.edge() - before);
      e.declaredSize = before + after;
      e.bytes = m.expected(m.edge() - before, before + after);
      ASSERT_EQ(dumpOf(m.at(m.edge() - before), before + after), reference(e)) << before << "/" << after;
    }
  }
}

TEST_F(Dump, ARangeThatStartsInUnreadableMemoryAndEntersReadableMemory) {
  Mapping m {{false, true}};
  Expected e;
  e.start = m.addr(pageSize - 5);
  e.declaredSize = 12;
  e.bytes = m.expected(pageSize - 5, 12);
  EXPECT_EQ(dumpOf(m.at(pageSize - 5), 12), reference(e));
}

TEST_F(Dump, ARangeAcrossAnUnreadableHole) {
  Mapping m {{true, false, false, true}};
  Expected e;
  e.start = m.addr(pageSize - 20);
  e.declaredSize = 2 * pageSize + 40;
  e.bytes = m.expected(pageSize - 20, 2 * pageSize + 40);
  EXPECT_EQ(dumpOf(m.at(pageSize - 20), 2 * pageSize + 40), reference(e));
}

TEST_F(Dump, TheSecondPageOfAMappingThatWasUnmappedIsUnreadable) {
  const std::size_t size {3 * pageSize};
  auto* p {static_cast<byte_t*>(::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0))};
  ASSERT_NE(p, MAP_FAILED);
  std::memset(p, 0x5A, size);
  ASSERT_EQ(::munmap(p + pageSize, pageSize), 0);
  Expected e;
  e.start = reinterpret_cast<uptr_t>(p) + pageSize - 4;
  e.declaredSize = 8;
  e.bytes = {byte_t{0x5A}, byte_t{0x5A}, byte_t{0x5A}, byte_t{0x5A}, std::nullopt, std::nullopt, std::nullopt, std::nullopt};
  EXPECT_EQ(dumpOf(p + pageSize - 4, 8), reference(e));
  ::munmap(p, pageSize);
  ::munmap(p + 2 * pageSize, pageSize);
}

TEST_F(Dump, AFreedHeapBlockDoesNotCrashTheDump) {
  // a dangling pointer to memory that was returned to the system
  const std::size_t size {8 * 1024 * 1024};
  auto* p {static_cast<byte_t*>(::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0))};
  ASSERT_NE(p, MAP_FAILED);
  p[0] = 1;
  ::munmap(p, size);
  const std::string text {dumpOf(p, 32)};
  EXPECT_EQ(tokensOf(text).size(), 32u);
  for (const std::string& token : tokensOf(text)) {
    EXPECT_EQ(token, "??");
  }
}

TEST_F(Dump, AWrongSizeOverAnObjectShowsWhatIsThereAndDoesNotCrash) {
  // the sort of mistake the library is for: the size of the object is taken as 500
  for (const auto mode : checkedReadModes) {
    memDump::detail::readMode = mode;
    char c {'D'};
    std::ostringstream os;
    EXPECT_TRUE(memDump::dumpMemory(&c, 500, "", os)) << name(mode);
    const auto tokens {tokensOf(os.str())};
    ASSERT_EQ(tokens.size(), 500u);
    EXPECT_EQ(tokens[0], "44");
  }
}

TEST_F(Dump, EveryModeGivesTheSameBytes) {
  Mapping m {{true, true, true}};
  const std::string reference {dumpOf(m.at(11), 3 * pageSize - 100)};
  for (const auto mode : {ReadMode::Pipe}) {
    memDump::detail::readMode = mode;
    EXPECT_EQ(dumpOf(m.at(11), 3 * pageSize - 100), reference) << name(mode);
  }
  memDump::detail::readMode = ReadMode::Unchecked;
  std::string unchecked {dumpOf(m.at(11), 3 * pageSize - 100)};
  const std::string note {"\n[memDump:dumpMemory] memory cannot be probed here: the bytes were read unchecked"};
  const auto at {unchecked.find(note)};
  ASSERT_NE(at, std::string::npos);
  unchecked.erase(at, note.size());
  EXPECT_EQ(unchecked, reference);
}

////////////////////////////////////////////////////////////////////////////////
// The streams
class CountingBuf : public std::stringbuf {
public:
  int syncs {0};
  int sync() override { ++syncs; return std::stringbuf::sync(); }
};

TEST_F(Dump, TheStreamIsFlushed) {
  CountingBuf buf;
  std::ostream os {&buf};
  int x {1};
  memDump::dumpMemory(&x, sizeof x, "", os);
  EXPECT_GE(buf.syncs, 1);
  const int after {buf.syncs};
  memDump::dumpMemory(static_cast<const void*>(nullptr), 1, "", os);  // a note is flushed too
  EXPECT_GT(buf.syncs, after);
}

TEST_F(Dump, AFailedStreamGetsNothingAndTheCallReturnsFalse) {
  std::ostringstream os;
  os.setstate(std::ios::badbit);
  int x {1};
  EXPECT_FALSE(memDump::dumpMemory(&x, sizeof x, "", os));
  EXPECT_TRUE(os.str().empty());
  Mapping m {{true}};
  EXPECT_FALSE(memDump::dumpMemory(m.data(), 1000, "", os));
  EXPECT_FALSE(memDump::dumpMemory(static_cast<const void*>(nullptr), 1, "", os));  // the note is lost, too
}

TEST_F(Dump, AStreamThatFailsInTheMiddleOfABigDump) {
  struct FailingBuf : std::streambuf {
    std::size_t taken {0};
    std::streamsize xsputn(const char*, std::streamsize n) override {
      if (taken > 100) {
        return 0;
      }
      taken += static_cast<std::size_t>(n);
      return n;
    }
    int_type overflow(int_type) override { return traits_type::eof(); }
  } buf;
  std::ostream os {&buf};
  std::vector<byte_t> big(500000, 0x11);
  memDump::setMaxDumpSize(big.size());
  EXPECT_FALSE(memDump::dumpMemory(big.data(), big.size(), "", os));
  EXPECT_TRUE(os.bad());
}

TEST_F(Dump, AStreamThatThrowsDoesNotLeakDescriptors) {
  struct ThrowingBuf : std::streambuf {
    std::streamsize xsputn(const char*, std::streamsize) override { throw std::runtime_error("sink"); }
    int_type overflow(int_type) override { throw std::runtime_error("sink"); }
  };
  Mapping m {{true, false}};
  for (const auto mode : checkedReadModes) {
    memDump::detail::readMode = mode;
    ThrowingBuf buf;
    std::ostream os {&buf};
    const std::size_t before {openFileDescriptors()};
    for (int i {0}; i < 50; ++i) {
      // the exception of the buffer is turned into badbit by the stream, which does not throw
      memDump::dumpMemory(m.data(), pageSize + 100, "", os);
      os.clear();
    }
    EXPECT_EQ(openFileDescriptors(), before) << name(mode);
  }
}

TEST_F(Dump, AStreamWithExceptionsEnabledThrowsAndLeaksNothing) {
  struct FailBuf : std::streambuf {
    std::streamsize xsputn(const char*, std::streamsize) override { return 0; }
    int_type overflow(int_type) override { return traits_type::eof(); }
  };
  Mapping m {{true, false}};
  memDump::detail::readMode = ReadMode::Pipe;
  FailBuf buf;
  std::ostream os {&buf};
  os.exceptions(std::ios::badbit | std::ios::failbit);
  const std::size_t before {openFileDescriptors()};
  for (int i {0}; i < 20; ++i) {
    EXPECT_THROW(memDump::dumpMemory(m.data(), pageSize + 100, "", os), std::ios_base::failure);
    os.clear();
  }
  EXPECT_EQ(openFileDescriptors(), before);  // the reader closed its pipe while the exception went by
}

TEST_F(Dump, TwoDumpsInARowAreTwoCompleteDumps) {
  Mapping m {{true}};
  std::ostringstream one, two;
  memDump::dumpMemory(m.at(3), 20, "", one);
  memDump::dumpMemory(m.at(3), 20, "", two);
  memDump::dumpMemory(m.at(3), 20, "", two);
  EXPECT_EQ(two.str(), one.str() + one.str());
}

TEST_F(Dump, TheDefaultStreamIsStdCout) {
  // capture std::cout through its buffer
  std::ostringstream captured;
  auto* old {std::cout.rdbuf(captured.rdbuf())};
  int x {0x11223344};
  memDump::dumpMemory(&x, sizeof x);
  std::cout.rdbuf(old);
  EXPECT_NE(captured.str().find("44 33 22 11"), std::string::npos);
}

////////////////////////////////////////////////////////////////////////////////
// Colours
TEST_F(Dump, ColoursAreAddedWhenAsked) {
  memDump::setColorMode(memDump::ColorMode::Always);
  Mapping m {{true, false}};
  for (const std::size_t offset : {0u, 5u, 15u}) {
    for (const std::size_t size : {1u, 16u, 40u}) {
      Expected e {expectation(m.at(offset), size)};
      e.color = true;
      ASSERT_EQ(dumpOf(m.at(offset), size), reference(e)) << offset << "/" << size;
    }
  }
  // with unreadable bytes: the question marks are yellow, and the colour goes back to red
  Expected e;
  e.start = m.addr(pageSize - 6);
  e.declaredSize = 12;
  e.bytes = m.expected(pageSize - 6, 12);
  e.color = true;
  EXPECT_EQ(dumpOf(m.at(pageSize - 6), 12), reference(e));
}

TEST_F(Dump, ColoursAreNotAddedWhenNotAsked) {
  memDump::setColorMode(memDump::ColorMode::Never);
  Mapping m {{true}};
  EXPECT_EQ(dumpOf(m.data(), 64).find('\033'), std::string::npos);
}

TEST_F(Dump, EveryLineEndsItsColour) {
  memDump::setColorMode(memDump::ColorMode::Always);
  Mapping m {{true}};
  const std::string text {dumpOf(m.at(3), 100)};
  std::istringstream lines {text};
  int dataLines {0};
  for (std::string line; std::getline(lines, line);) {
    if (line.rfind("0x", 0) == 0) {
      ++dataLines;
      EXPECT_EQ(line.substr(line.size() - 4), "\033[0m") << line;
    }
  }
  EXPECT_EQ(dataLines, 7);
}

////////////////////////////////////////////////////////////////////////////////
// Random layouts: whatever the pointer and the size, the dump is what the layout says
TEST_F(Dump, RandomRangesOverRandomMappings) {
  std::mt19937_64 random {12345};
  for (int round {0}; round < 300; ++round) {
    std::vector<bool> layout;
    const std::size_t pages {1 + random() % 6};
    for (std::size_t p {0}; p < pages; ++p) {
      layout.push_back(random() % 3 != 0);
    }
    Mapping m {layout};
    const std::size_t offset {random() % m.size()};
    const std::size_t size {1 + random() % (m.size() + 200 - offset)};  // can go past the mapping
    Expected e;
    e.start = m.addr(offset);
    e.declaredSize = size;
    e.bytes = m.expected(offset, size);
    const auto mode {checkedReadModes[random() % 2]};
    memDump::detail::readMode = mode;
    ASSERT_EQ(dumpOf(m.at(offset), size), reference(e)) << "round " << round << " offset " << offset << " size " << size << " " << name(mode);
  }
}

TEST_F(Dump, RandomRangesAnywhereDoNotCrash) {
  // pointers and sizes made of random bits: nothing may crash, and the output is well formed
  std::mt19937_64 random {777};
  memDump::setMaxDumpSize(300);
  for (int round {0}; round < 500; ++round) {
    const uptr_t start {random() >> (random() % 40)};
    const std::size_t size {static_cast<std::size_t>(random() >> (random() % 64))};
    std::ostringstream os;
    const bool written {memDump::dumpMemory(reinterpret_cast<const void*>(start), size, "", os)};
    if (written) {
      ASSERT_EQ(os.str().rfind("[memDump:dumpMemory]---", 0), 0u);
      ASSERT_EQ(os.str().substr(os.str().size() - 72), std::string(71, '-') + "\n");
    } else {
      ASSERT_EQ(os.str().rfind("[memDump:dumpMemory] ", 0), 0u) << start << " " << size;
    }
  }
}
}  // namespace
