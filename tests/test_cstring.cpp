//
// test_cstring.cpp
//
// dumpMemory(const char*): the string without its terminator, found with the safe reader
//
#include "support.h"

#include <random>

namespace {
using namespace mdt;
using memDump::detail::ReadMode;

class CString : public StateFixture {
protected:
  static std::string dumpOf(const char* s) {
    std::ostringstream os;
    memDump::dumpMemory(s, os);
    return os.str();
  }
  // What the dump of the 'length' characters at 'p' must be, the string being all readable.
  // 'notes' are the lines written before the dump: those of the string
  static std::string expectedFor(const char* p, std::size_t length, const std::vector<std::string>& notes = {}) {
    Expected e;
    e.start = reinterpret_cast<uptr_t>(p);
    e.declaredSize = length;
    e.label = length == 1 ? "const char" : "const char[" + std::to_string(length) + "]";
    e.bytes = bytesAt(p, length);
    std::string text;
    for (const std::string& note : notes) {
      text += "[memDump:dumpMemory] " + note + "\n";
    }
    return text + reference(e);
  }
};

TEST_F(CString, TheLabelIsConstCharArrayWithTheLength) {
  const char* text {"Hello"};
  EXPECT_EQ(dumpOf(text), expectedFor(text, 5));
}

TEST_F(CString, TheTerminatorIsNotDumped) {
  const char text[] {"Hello World!"};
  const std::string dump {dumpOf(text)};
  EXPECT_EQ(dump, expectedFor(text, 12));
  EXPECT_TRUE(showsBytes(dump, "48 65 6C 6C 6F 20 57 6F 72 6C 64 21")) << dump;
}

TEST_F(CString, OneCharacterIsLabelledConstChar) {
  const char text[] {"A"};
  const std::string dump {dumpOf(text)};
  EXPECT_EQ(dump, expectedFor(text, 1));
  EXPECT_NE(dump.find("Type const char of 1 byte - "), std::string::npos);
}

TEST_F(CString, TwoCharacters) {
  const char text[] {"AB"};
  EXPECT_NE(dumpOf(text).find("Type const char[2] of 2 bytes - "), std::string::npos);
}

TEST_F(CString, AStringWithEveryNonZeroByte) {
  char text[256];
  for (int i {0}; i < 255; ++i) {
    text[i] = static_cast<char>(i + 1);
  }
  text[255] = 0;
  EXPECT_EQ(dumpOf(text), expectedFor(text, 255));
}

TEST_F(CString, TheSignOfACharDoesNotMatter) {
  const char text[] {static_cast<char>(0xFF), static_cast<char>(0x80), static_cast<char>(0x7F), 0};
  const auto tokens {tokensOf(dumpOf(text))};
  ASSERT_EQ(tokens.size(), 3u);
  EXPECT_EQ(tokens[0], "FF");
  EXPECT_EQ(tokens[1], "80");
  EXPECT_EQ(tokens[2], "7F");
}

TEST_F(CString, ANullPointer) {
  std::ostringstream os;
  const char* none {nullptr};
  EXPECT_FALSE(memDump::dumpMemory(none, os));
  EXPECT_EQ(os.str(), nothing("null C string"));
}

TEST_F(CString, AnEmptyString) {
  std::ostringstream os;
  const char* empty {""};
  EXPECT_FALSE(memDump::dumpMemory(empty, os));
  EXPECT_EQ(os.str(), nothing("empty C string"));
}

TEST_F(CString, AStringThatCannotBeRead) {
  Mapping m {{false, true}};
  std::ostringstream os;
  EXPECT_FALSE(memDump::dumpMemory(reinterpret_cast<const char*>(m.at(10)), os));
  EXPECT_EQ(os.str(), nothing("C string not readable"));
}

TEST_F(CString, TheNullPageAndTheTopOfTheAddressSpace) {
  for (const uptr_t a : {uptr_t{1}, uptr_t{4095}, std::numeric_limits<uptr_t>::max(), std::numeric_limits<uptr_t>::max() - 100}) {
    std::ostringstream os;
    EXPECT_FALSE(memDump::dumpMemory(reinterpret_cast<const char*>(a), os)) << a;
    EXPECT_EQ(os.str(), nothing("C string not readable")) << a;
  }
}

TEST_F(CString, EveryAlignmentAndLengthAgainstTheReference) {
  Mapping m {{true, true}};
  for (std::size_t offset {0}; offset < 20; ++offset) {
    for (std::size_t length {1}; length <= 40; ++length) {
      char* p {reinterpret_cast<char*>(m.at(offset))};
      std::memset(p, 'x', length);
      p[length] = 0;
      ASSERT_EQ(dumpOf(p), expectedFor(p, length)) << offset << "/" << length;
    }
  }
}

TEST_F(CString, AStringThatEndsExactlyAtTheEndOfAPage) {
  // the terminator is the first byte of the next page, which is readable
  Mapping m {{true, true}};
  char* p {reinterpret_cast<char*>(m.at(pageSize - 10))};
  std::memset(p, 'a', 10);
  m.at(pageSize)[0] = 0;
  EXPECT_EQ(dumpOf(p), expectedFor(p, 10));
}

TEST_F(CString, AStringWhoseTerminatorIsTheLastByteOfReadableMemory) {
  EdgeMapping m;
  char* p {reinterpret_cast<char*>(m.at(m.edge() - 6))};
  std::memset(p, 'b', 5);
  p[5] = 0;
  EXPECT_EQ(dumpOf(p), expectedFor(p, 5));
}

TEST_F(CString, AStringWithoutTerminatorStopsAtTheEndOfReadableMemory) {
  for (const auto mode : checkedReadModes) {
    memDump::detail::readMode = mode;
    EdgeMapping m;
    char* p {reinterpret_cast<char*>(m.at(m.edge() - 7))};
    std::memset(p, 'c', 7);
    EXPECT_EQ(dumpOf(p), expectedFor(p, 7, {"C string without terminator in readable memory: dumping its 7 readable bytes"})) << name(mode);
  }
}

TEST_F(CString, OneReadableByteWithoutTerminatorIsOneByte) {
  EdgeMapping m;
  char* p {reinterpret_cast<char*>(m.at(m.edge() - 1))};
  *p = 'z';
  EXPECT_EQ(dumpOf(p), expectedFor(p, 1, {"C string without terminator in readable memory: dumping its 1 readable byte"}));
}

TEST_F(CString, AStringWithoutTerminatorAcrossManyPagesIsReadUpToTheLimit) {
  Mapping m {std::vector<bool>(20, true)};
  std::memset(m.data(), 'k', m.size());
  memDump::setMaxDumpSize(50000);
  char* p {reinterpret_cast<char*>(m.at(100))};
  const std::string dump {dumpOf(p)};
  EXPECT_NE(dump.find("[memDump:dumpMemory] C string longer than 50000 bytes: dumping its first 50000 bytes (the limit is set by setMaxDumpSize)"), std::string::npos);
  EXPECT_EQ(tokensOf(dump).size(), 50000u);
}

TEST_F(CString, TerminatorsAtEveryChunkBoundary) {
  Mapping m {{true, true, true}};
  for (const std::size_t end : {pageSize - 2, pageSize - 1, pageSize, pageSize + 1, 2 * pageSize - 1, 2 * pageSize, 2 * pageSize + 1}) {
    std::memset(m.data(), 'q', m.size());
    m.at(end)[0] = 0;
    for (const std::size_t start : {0u, 1u, 3u, 4095u, 4096u}) {
      if (start >= end) {
        continue;
      }
      char* p {reinterpret_cast<char*>(m.at(start))};
      memDump::setMaxDumpSize(memDump::defaultMaxDumpSize);
      ASSERT_EQ(dumpOf(p), expectedFor(p, end - start)) << start << ".." << end;
    }
  }
}

////////////////////////////////////////////////////////////////////////////////
// The limit
TEST_F(CString, AStringAtTheLimitIsNotCut) {
  memDump::setMaxDumpSize(100);
  std::string s(100, 'n');
  const std::string dump {dumpOf(s.c_str())};
  EXPECT_EQ(dump, expectedFor(s.c_str(), 100));
}

TEST_F(CString, AStringOneOverTheLimitIsCutAndSaysSo) {
  memDump::setMaxDumpSize(100);
  std::string s(101, 'n');
  const std::string dump {dumpOf(s.c_str())};
  EXPECT_EQ(dump.find("[memDump:dumpMemory] C string longer than 100 bytes: dumping its first 100 bytes (the limit is set by setMaxDumpSize)\n"), 0u);
  EXPECT_NE(dump.find("Type const char[100] of 100 bytes"), std::string::npos);
  EXPECT_EQ(tokensOf(dump).size(), 100u);
}

TEST_F(CString, AStringMuchLongerThanTheLimit) {
  memDump::setMaxDumpSize(10);
  std::string s(100000, 'n');
  const std::string dump {dumpOf(s.c_str())};
  EXPECT_NE(dump.find("C string longer than 10 bytes: dumping its first 10 bytes"), std::string::npos);
  EXPECT_EQ(tokensOf(dump).size(), 10u);
}

TEST_F(CString, ALimitOfOne) {
  memDump::setMaxDumpSize(1);
  const std::string one {dumpOf("a")};
  EXPECT_EQ(one.find("longer than"), std::string::npos);
  EXPECT_NE(one.find("Type const char of 1 byte"), std::string::npos);
  const std::string two {dumpOf("ab")};
  EXPECT_EQ(two.find("[memDump:dumpMemory] C string longer than 1 byte: dumping its first 1 byte (the limit is set by setMaxDumpSize)\n"), 0u);
  EXPECT_EQ(tokensOf(two).size(), 1u);
}

TEST_F(CString, TheLimitAtEveryLengthAroundIt) {
  for (const std::size_t limit : {1u, 2u, 3u, 15u, 16u, 17u, 4095u, 4096u, 4097u}) {
    memDump::setMaxDumpSize(limit);
    for (const std::size_t length : {limit - 1, limit, limit + 1, limit + 2}) {
      if (length == 0) {
        continue;
      }
      std::string s(length, 'w');
      const std::string dump {dumpOf(s.c_str())};
      const std::size_t shown {std::min(length, limit)};
      ASSERT_EQ(tokensOf(dump).size(), shown) << limit << "/" << length;
      ASSERT_EQ(dump.find("longer than") != std::string::npos, length > limit) << limit << "/" << length;
    }
  }
}

TEST_F(CString, ALimitAsLargeAsPossibleDoesNotOverflow) {
  memDump::setMaxDumpSize(std::numeric_limits<std::size_t>::max());
  const char* text {"short"};
  EXPECT_EQ(dumpOf(text), expectedFor(text, 5));
  // and a string that runs into unreadable memory stops there, not 2^64 bytes later
  EdgeMapping m;
  char* p {reinterpret_cast<char*>(m.at(m.edge() - 3))};
  std::memset(p, 'u', 3);
  EXPECT_EQ(dumpOf(p), expectedFor(p, 3, {"C string without terminator in readable memory: dumping its 3 readable bytes"}));
}

TEST_F(CString, TheLimitIsNotUsedByTheNextDumpOfAnotherKind) {
  memDump::setMaxDumpSize(4);
  std::string s(10, 'n');
  dumpOf(s.c_str());
  memDump::setMaxDumpSize(memDump::defaultMaxDumpSize);
  EXPECT_EQ(tokensOf(dumpOf(s.c_str())).size(), 10u);
}

////////////////////////////////////////////////////////////////////////////////
// The ways of reading
TEST_F(CString, EveryModeGivesTheSameDump) {
  Mapping m {{true, true}};
  char* p {reinterpret_cast<char*>(m.at(4000))};
  std::memset(p, 'm', 200);
  p[200] = 0;
  const std::string expected {expectedFor(p, 200)};
  for (const auto mode : checkedReadModes) {
    memDump::detail::readMode = mode;
    EXPECT_EQ(dumpOf(p), expected) << name(mode);
  }
  memDump::detail::readMode = ReadMode::Unchecked;
  std::string unchecked {dumpOf(p)};
  const std::string note {"\n[memDump:dumpMemory] memory cannot be probed here: the bytes were read unchecked"};
  ASSERT_NE(unchecked.find(note), std::string::npos);
  unchecked.erase(unchecked.find(note), note.size());
  EXPECT_EQ(unchecked, expected);
}

TEST_F(CString, UncheckedStopsAtTheTerminator) {
  memDump::detail::readMode = ReadMode::Unchecked;
  const char text[] {"abc"};
  const std::string dump {dumpOf(text)};
  EXPECT_NE(dump.find("Type const char[3] of 3 bytes"), std::string::npos);
  EXPECT_NE(dump.find("memory cannot be probed here"), std::string::npos);
}

TEST_F(CString, ANoteThatBelongsToTheStringComesBeforeTheDump) {
  EdgeMapping m;
  char* p {reinterpret_cast<char*>(m.at(m.edge() - 4))};
  std::memset(p, 'e', 4);
  const std::string dump {dumpOf(p)};
  EXPECT_EQ(dump.find("[memDump:dumpMemory] C string without terminator"), 0u);
  EXPECT_NE(dump.find("\n[memDump:dumpMemory]---"), std::string::npos);
}

TEST_F(CString, TheNotesComeBeforeTheDumpAndAreFlushed) {
  struct CountingBuf : std::stringbuf {
    int syncs {0};
    int sync() override { ++syncs; return std::stringbuf::sync(); }
  } buf;
  std::ostream os {&buf};
  memDump::dumpMemory(static_cast<const char*>(nullptr), os);
  EXPECT_GE(buf.syncs, 1);
}

////////////////////////////////////////////////////////////////////////////////
TEST_F(CString, ColoursInAStringDump) {
  memDump::setColorMode(memDump::ColorMode::Always);
  const char text[] {"abc"};
  Expected e;
  e.start = reinterpret_cast<uptr_t>(text);
  e.declaredSize = 3;
  e.label = "const char[3]";
  e.bytes = bytesAt(text, 3);
  e.color = true;
  EXPECT_EQ(dumpOf(text), reference(e));
}

TEST_F(CString, RandomStringsOverRandomMappingsAgainstANaiveScan) {
  std::mt19937_64 random {4242};
  for (int round {0}; round < 300; ++round) {
    std::vector<bool> layout;
    const std::size_t pages {1 + random() % 5};
    for (std::size_t p {0}; p < pages; ++p) {
      layout.push_back(random() % 4 != 0);
    }
    Mapping m {layout};
    // terminators at random places in the readable pages
    for (std::size_t p {0}; p < pages; ++p) {
      if (layout[p] && random() % 2) {
        m.at(p * pageSize + random() % pageSize)[0] = 0;
      }
    }
    const std::size_t offset {random() % m.size()};
    memDump::setMaxDumpSize(1 + random() % 6000);
    // the naive scan
    std::size_t length {0};
    bool terminated {false};
    while (offset + length < m.size() && m.expected(offset + length) && length < memDump::detail::dumpSizeLimit + 1) {
      if (*m.at(offset + length) == 0) {
        terminated = true;
        break;
      }
      ++length;
    }
    const bool tooLong {!terminated && length > memDump::detail::dumpSizeLimit};
    if (tooLong) {
      length = memDump::detail::dumpSizeLimit;
    }
    const char* p {reinterpret_cast<const char*>(m.at(offset))};
    const std::string dump {dumpOf(p)};
    if (length == 0) {
      EXPECT_EQ(dump, nothing(terminated ? "empty C string" : "C string not readable")) << round;
      continue;
    }
    std::vector<std::string> notes;
    if (tooLong) {
      notes.push_back("C string longer than " + std::to_string(memDump::detail::dumpSizeLimit) + (memDump::detail::dumpSizeLimit == 1 ? " byte" : " bytes") +
                      ": dumping its first " + std::to_string(length) + (length == 1 ? " byte" : " bytes") + " (the limit is set by setMaxDumpSize)");
    } else if (!terminated) {
      notes.push_back("C string without terminator in readable memory: dumping its " + std::to_string(length) + (length == 1 ? " readable byte" : " readable bytes"));
    }
    const std::string expected {expectedFor(p, length, notes)};
    ASSERT_EQ(dump, expected) << "round " << round << " offset " << offset << " limit " << memDump::detail::dumpSizeLimit;
  }
}
}  // namespace
