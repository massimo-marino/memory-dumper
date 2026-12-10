//
// test_settings.cpp
//
// The version, the settings (maximum size, colour mode), endianness, and what a call leaves
// behind in the program (errno, the formatting state of the stream, file descriptors)
//
#include "support.h"

#include <iomanip>
#include <iostream>

namespace {
using namespace mdt;
using Settings = StateFixture;

////////////////////////////////////////////////////////////////////////////////
// The tests are built as C++20, C++23 or C++26 (MEMDUMP_CXX_STANDARD): the library is the same
TEST(Language, TheTestsAreBuiltWithTheRequestedStandard) {
  // GCC 13 and Clang 18 say 202100 for C++23 (the value 202302 came later); C++26 compilers say
  // 202400 or more. A minimum, then: the point is that the standard asked for was the one used
  const long expected {MEMDUMP_TEST_CXX_STANDARD == 26 ? 202400L
                       : MEMDUMP_TEST_CXX_STANDARD == 23 ? 202100L : 202002L};
  EXPECT_GE(__cplusplus, expected);
}

TEST(Version, MacrosAndStringAgree) {
  const std::string expected {std::to_string(MEMDUMP_VERSION_MAJOR) + "." + std::to_string(MEMDUMP_VERSION_MINOR) + "." +
                              std::to_string(MEMDUMP_VERSION_PATCH)};
  EXPECT_EQ(std::string{MEMDUMP_VERSION}, expected);
  EXPECT_EQ(memDump::versionInfo(), "memDump: Version " + expected);
}

TEST(Version, IsSemanticVersion) {
  EXPECT_GE(MEMDUMP_VERSION_MAJOR, 0);
  EXPECT_GE(MEMDUMP_VERSION_MINOR, 0);
  EXPECT_GE(MEMDUMP_VERSION_PATCH, 0);
}

TEST(Version, VersionInfoIsStable) {
  EXPECT_EQ(memDump::versionInfo(), memDump::versionInfo());
  EXPECT_EQ(memDump::versionInfo().find("memDump: Version "), 0u);
  EXPECT_EQ(memDump::versionInfo().find('\n'), std::string::npos);  // no newline: the caller adds it
}

////////////////////////////////////////////////////////////////////////////////
TEST(Layout, NumbersTheTestsRelyOn) {
  EXPECT_EQ(memDump::detail::bytesPerLine, 16u);
  EXPECT_EQ(memDump::detail::groupSize, 4u);
  EXPECT_EQ(memDump::detail::ruleWidth, 71);
  EXPECT_EQ(memDump::detail::prefixWidth, 19);
  EXPECT_EQ(memDump::detail::addressDigits, 16);
  EXPECT_EQ(memDump::detail::tag, "[memDump:dumpMemory]");
  EXPECT_EQ(sizeof(memDump::uptr_t), sizeof(void*));
}

TEST(Layout, ColorCodes) {
  EXPECT_EQ(memDump::FGRED, "\033[1;31m");
  EXPECT_EQ(memDump::FGGREEN, "\033[1;32m");
  EXPECT_EQ(memDump::FGYELLOW, "\033[1;33m");
  EXPECT_EQ(memDump::RESET_COLOR, "\033[0m");
}

////////////////////////////////////////////////////////////////////////////////
TEST_F(Settings, DefaultStreamIsCout) {
  EXPECT_EQ(&memDump::defaultStream(), &std::cout);
}

TEST_F(Settings, DefaultMaxDumpSizeIsOneMiB) {
  EXPECT_EQ(memDump::defaultMaxDumpSize, 1024u * 1024u);
  EXPECT_EQ(memDump::detail::dumpSizeLimit, memDump::defaultMaxDumpSize);
}

TEST_F(Settings, SetMaxDumpSizeReturnsTheSizeInUse) {
  EXPECT_EQ(memDump::setMaxDumpSize(100), 100u);
  EXPECT_EQ(memDump::detail::dumpSizeLimit, 100u);
  EXPECT_EQ(memDump::setMaxDumpSize(1), 1u);
  EXPECT_EQ(memDump::setMaxDumpSize(2), 2u);
  EXPECT_EQ(memDump::setMaxDumpSize(memDump::defaultMaxDumpSize), memDump::defaultMaxDumpSize);
}

TEST_F(Settings, ZeroIsTakenAsOne) {
  EXPECT_EQ(memDump::setMaxDumpSize(0), 1u);
  EXPECT_EQ(memDump::detail::dumpSizeLimit, 1u);
}

TEST_F(Settings, TheLargestSizeLeavesRoomForTheOneByteLookAhead) {
  constexpr std::size_t max {std::numeric_limits<std::size_t>::max()};
  EXPECT_EQ(memDump::setMaxDumpSize(max), max - 1);
  EXPECT_EQ(memDump::setMaxDumpSize(max - 1), max - 1);
  EXPECT_EQ(memDump::setMaxDumpSize(max - 2), max - 2);
}

TEST_F(Settings, SetColorModeReturnsTheModeInUse) {
  EXPECT_EQ(memDump::setColorMode(memDump::ColorMode::Always), memDump::ColorMode::Always);
  EXPECT_EQ(memDump::detail::colorMode, memDump::ColorMode::Always);
  EXPECT_EQ(memDump::setColorMode(memDump::ColorMode::Never), memDump::ColorMode::Never);
  EXPECT_EQ(memDump::setColorMode(memDump::ColorMode::Auto), memDump::ColorMode::Auto);
}

TEST_F(Settings, AlwaysAndNeverDoNotLookAtTheStream) {
  std::ostringstream os;
  memDump::setColorMode(memDump::ColorMode::Always);
  EXPECT_TRUE(memDump::useColor(os));
  EXPECT_TRUE(memDump::useColor(std::cout));
  EXPECT_TRUE(memDump::useColor(std::cerr));
  EXPECT_TRUE(memDump::useColor());
  memDump::setColorMode(memDump::ColorMode::Never);
  EXPECT_FALSE(memDump::useColor(os));
  EXPECT_FALSE(memDump::useColor(std::cout));
  EXPECT_FALSE(memDump::useColor(std::cerr));
  EXPECT_FALSE(memDump::useColor());
}

TEST_F(Settings, AutoGivesPlainTextToStreamsThatAreNotTheStandardOnes) {
  memDump::setColorMode(memDump::ColorMode::Auto);
  std::ostringstream os;
  EXPECT_FALSE(memDump::useColor(os));
  std::ofstream file {"/dev/null"};
  EXPECT_FALSE(memDump::useColor(file));
  std::ostream viaCoutBuffer {std::cout.rdbuf()};  // writes to the terminal, but is not std::cout
  EXPECT_FALSE(memDump::useColor(viaCoutBuffer));
}

TEST_F(Settings, ResetMemoryProbingRaisesTheReadMode) {
  memDump::detail::readMode = memDump::detail::ReadMode::Unchecked;
  memDump::resetMemoryProbing();
  EXPECT_EQ(memDump::detail::readMode, memDump::detail::ReadMode::ProcessVm);
  memDump::detail::readMode = memDump::detail::ReadMode::Pipe;
  memDump::resetMemoryProbing();
  EXPECT_EQ(memDump::detail::readMode, memDump::detail::ReadMode::ProcessVm);
  memDump::resetMemoryProbing();  // twice: nothing happens
  EXPECT_EQ(memDump::detail::readMode, memDump::detail::ReadMode::ProcessVm);
}

TEST_F(Settings, DumpingWorksInTheDefaultMode) {
  // A dump of valid memory must not lower the mode: this machine allows process_vm_readv, and
  // the other tests rely on it (if it does not, they are skipped where they depend on it)
  int x {1};
  std::ostringstream os;
  ASSERT_TRUE(memDump::dumpMemory(&x, os));
  if (memDump::detail::readMode != memDump::detail::ReadMode::ProcessVm) {
    GTEST_SKIP() << "process_vm_readv is not available here: the mode went down to "
                 << name(memDump::detail::readMode);
  }
}

////////////////////////////////////////////////////////////////////////////////
TEST_F(Settings, CheckEndiannessSaysWhatThisMachineIs) {
  std::ostringstream os;
  memDump::checkEndianness(os);
  if constexpr (std::endian::native == std::endian::little) {
    EXPECT_EQ(os.str(), "\ncheckEndianness: little-endian\n");
  } else if constexpr (std::endian::native == std::endian::big) {
    EXPECT_EQ(os.str(), "\ncheckEndianness: big-endian\n");
  } else {
    EXPECT_EQ(os.str(), "\ncheckEndianness: mixed-endian\n");
  }
}

TEST_F(Settings, CheckEndiannessIgnoresTheFormattingOfTheStream) {
  std::ostringstream plain, formatted;
  formatted << std::setw(60) << std::setfill('*') << std::left;
  memDump::checkEndianness(plain);
  memDump::checkEndianness(formatted);
  EXPECT_EQ(plain.str(), formatted.str());
}

TEST_F(Settings, CheckEndiannessFlushesTheStream) {
  struct CountingBuf : std::stringbuf {
    int syncs {0};
    int sync() override { ++syncs; return std::stringbuf::sync(); }
  } buf;
  std::ostream os {&buf};
  memDump::checkEndianness(os);
  EXPECT_GE(buf.syncs, 1);
}

TEST_F(Settings, CheckEndiannessOnAFailedStreamDoesNotCrash) {
  std::ostringstream os;
  os.setstate(std::ios::badbit);
  memDump::checkEndianness(os);
  EXPECT_TRUE(os.str().empty());
}

////////////////////////////////////////////////////////////////////////////////
// What a call leaves behind
TEST_F(Settings, ErrnoIsNotChangedByADump) {
  // dumping is for debugging, and is called between a failing call and the test of errno
  int x {7};
  Mapping m {{true, false}};
  for (const auto mode : allReadModes) {
    memDump::detail::readMode = mode;
    for (const int e : {0, ENOENT, EACCES, 12345}) {
      std::ostringstream os;
      errno = e;
      memDump::dumpMemory(&x, os);
      EXPECT_EQ(errno, e) << name(mode) << ": dump of valid memory";
      if (mode != memDump::detail::ReadMode::Unchecked) {  // unchecked reads would crash: that is what the mode means
        errno = e;
        memDump::dumpMemory(m.at(pageSize - 8), 16, "", os);  // runs into an unreadable page
        EXPECT_EQ(errno, e) << name(mode) << ": dump of memory that cannot be read";
      }
      errno = e;
      memDump::dumpMemory(static_cast<const void*>(nullptr), 4, "", os);
      EXPECT_EQ(errno, e) << name(mode) << ": nothing to dump";
    }
    memDump::resetMemoryProbing();
  }
}

TEST_F(Settings, ErrnoIsNotChangedByAStringDump) {
  const char text[] {"abc"};
  std::ostringstream os;
  for (const int e : {0, ENOENT, 12345}) {
    errno = e;
    memDump::dumpMemory(static_cast<const char*>(text), os);
    EXPECT_EQ(errno, e);
    errno = e;
    memDump::dumpMemory(static_cast<const char*>(nullptr), os);
    EXPECT_EQ(errno, e);
  }
}

TEST_F(Settings, ErrnoIsNotChangedByUseColor) {
  memDump::setColorMode(memDump::ColorMode::Auto);
  errno = 12345;
  memDump::useColor(std::cout);
  EXPECT_EQ(errno, 12345);
  memDump::setColorMode(memDump::ColorMode::Auto);
  memDump::useColor(std::cerr);
  EXPECT_EQ(errno, 12345);
}

TEST_F(Settings, TheFormattingStateOfTheStreamIsNotLookedAtNorChanged) {
  int x {0x01234567};
  std::ostringstream reference, formatted;
  formatted << std::setw(50) << std::setfill('#') << std::hex << std::showbase << std::uppercase
            << std::left << std::showpos << std::setprecision(3) << std::boolalpha;
  const auto flags {formatted.flags()};
  const auto width {formatted.width()};
  const auto fill {formatted.fill()};
  const auto precision {formatted.precision()};
  memDump::dumpMemory(&x, reference);
  memDump::dumpMemory(&x, formatted);
  EXPECT_EQ(reference.str(), formatted.str());
  EXPECT_EQ(formatted.flags(), flags);
  EXPECT_EQ(formatted.width(), width);
  EXPECT_EQ(formatted.fill(), fill);
  EXPECT_EQ(formatted.precision(), precision);
}

TEST_F(Settings, TheNotesIgnoreTheFormattingOfTheStreamToo) {
  std::ostringstream reference, formatted;
  formatted << std::setw(80) << std::setfill('*') << std::hex << std::showbase;
  memDump::dumpMemory(static_cast<const void*>(nullptr), 4, "", reference);
  memDump::dumpMemory(static_cast<const void*>(nullptr), 4, "", formatted);
  EXPECT_EQ(reference.str(), formatted.str());
  memDump::setMaxDumpSize(5000);
  std::string longText(6000, 'q');
  std::ostringstream a, b;
  b << std::hex << std::showbase << std::setw(30);
  memDump::dumpMemory(longText.c_str(), a);
  memDump::dumpMemory(longText.c_str(), b);
  EXPECT_EQ(a.str(), b.str());
  EXPECT_NE(a.str().find("longer than 5000 bytes"), std::string::npos);  // 5000, not 0x1388
}

TEST_F(Settings, NoFileDescriptorIsLeaked) {
  int x {5};
  Mapping m {{true, false, true}};
  for (const auto mode : checkedReadModes) {
    memDump::detail::readMode = mode;
    const std::size_t before {openFileDescriptors()};
    for (int i {0}; i < 200; ++i) {
      std::ostringstream os;
      memDump::dumpMemory(&x, os);
      memDump::dumpMemory(m.at(pageSize - 100), 3 * pageSize - 20, "", os);
      memDump::dumpMemory(static_cast<const char*>("text"), os);
    }
    EXPECT_EQ(openFileDescriptors(), before) << name(mode);
  }
}
}  // namespace
