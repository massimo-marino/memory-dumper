//
// test_reader.cpp
//
// The Reader: the bytes that can be read are returned, the ones that cannot are not, and nothing
// outside the range it was made for is ever asked from the kernel
//
#include "support.h"

namespace {
using namespace mdt;
using memDump::detail::ReadMode;
using memDump::detail::Reader;

class ReaderTest : public StateFixture, public ::testing::WithParamInterface<ReadMode> {
protected:
  void SetUp() override {
    StateFixture::SetUp();
    memDump::detail::readMode = GetParam();
  }
};

INSTANTIATE_TEST_SUITE_P(Modes, ReaderTest, ::testing::ValuesIn(allReadModes),
                         [] (const auto& param) { return std::string{name(param.param)}; });

// In the unchecked mode memory that cannot be read cannot be asked for either
bool checks() { return memDump::detail::readMode != ReadMode::Unchecked; }

TEST_P(ReaderTest, ReadsEveryByteOfAnObject) {
  std::vector<byte_t> data(300);
  for (std::size_t i {0}; i < data.size(); ++i) {
    data[i] = static_cast<byte_t>(i * 3 + 1);
  }
  Reader reader {data.data(), data.size()};
  for (std::size_t i {0}; i < data.size(); ++i) {
    const auto b {reader.at(reinterpret_cast<uptr_t>(data.data()) + i)};
    ASSERT_TRUE(b) << i;
    EXPECT_EQ(*b, data[i]) << i;
  }
  EXPECT_EQ(reader.unchecked(), GetParam() == ReadMode::Unchecked);
}

TEST_P(ReaderTest, ReadsInAnyOrder) {
  Mapping m {{true, true}};
  Reader reader {m.data() + 100, 2 * pageSize - 200};
  for (const std::size_t offset : {5000u, 100u, 4095u, 4096u, 4097u, 101u, 8000u, 4000u, 100u}) {
    const auto b {reader.at(m.addr(offset))};
    ASSERT_TRUE(b) << offset;
    EXPECT_EQ(*b, Mapping::pattern(offset)) << offset;
  }
}

TEST_P(ReaderTest, ReadsAcrossPagesAndTheEdgesOfTheRange) {
  Mapping m {{true, true, true}};
  for (const std::size_t from : {0u, 1u, 4095u, 4096u, 4097u, 8191u}) {
    for (const std::size_t length : {1u, 2u, 4096u, 4097u, 8192u}) {
      if (from + length > m.size()) {
        continue;
      }
      Reader reader {m.at(from), length};
      for (std::size_t i {0}; i < length; ++i) {
        const auto b {reader.at(m.addr(from + i))};
        ASSERT_TRUE(b) << from << "+" << i;
        ASSERT_EQ(*b, Mapping::pattern(from + i)) << from << "+" << i;
      }
    }
  }
}

TEST_P(ReaderTest, MemoryThatCannotBeReadIsNotReturned) {
  if (!checks()) {
    GTEST_SKIP() << "the unchecked mode cannot tell";
  }
  Mapping m {{true, false, true, false, false, true}};
  Reader reader {m.data(), m.size()};
  for (std::size_t offset {0}; offset < m.size(); offset += 97) {
    const auto b {reader.at(m.addr(offset))};
    EXPECT_EQ(b, m.expected(offset)) << offset;
  }
  // the first and the last byte of every page
  for (std::size_t p {0}; p < 6; ++p) {
    for (const std::size_t offset : {p * pageSize, p * pageSize + pageSize - 1}) {
      EXPECT_EQ(reader.at(m.addr(offset)), m.expected(offset)) << offset;
    }
  }
}

TEST_P(ReaderTest, AReaderThatMetAnUnreadablePageCanReadTheNextOne) {
  if (!checks()) {
    GTEST_SKIP();
  }
  Mapping m {{false, true}};
  Reader reader {m.data(), m.size()};
  EXPECT_FALSE(reader.at(m.addr(4095)));
  EXPECT_TRUE(reader.at(m.addr(4096)));
  EXPECT_FALSE(reader.at(m.addr(10)));
  EXPECT_EQ(reader.at(m.addr(5000)), Mapping::pattern(5000));
}

TEST_P(ReaderTest, ARangeThatEndsAtTheEdgeOfReadableMemoryIsReadWithoutTouchingWhatFollows) {
  EdgeMapping m;
  Reader reader {m.at(m.edge() - 10), 10};
  for (std::size_t i {0}; i < 10; ++i) {
    EXPECT_EQ(reader.at(m.addr(m.edge() - 10 + i)), Mapping::pattern(m.edge() - 10 + i)) << i;
  }
}

TEST_P(ReaderTest, TheRangeIsWhatIsAskedForAndNotTheWholePage) {
  if (!checks()) {
    GTEST_SKIP();
  }
  // The range is the last 4 bytes of the readable memory: if the reader asked for the 4 KiB
  // block it would be refused as a whole, as the page after the edge cannot be read; a chunk is
  // inside one page, so it is not, but the range must still be all that is copied
  EdgeMapping m;
  Reader reader {m.at(m.edge() - 4), 4};
  EXPECT_EQ(reader.at(m.addr(m.edge() - 1)), Mapping::pattern(m.edge() - 1));
}

TEST_P(ReaderTest, ALengthOfZeroOrAHugeOneIsAccepted) {
  if (!checks()) {
    GTEST_SKIP();
  }
  Mapping m {{true}};
  Reader empty {m.data(), 0};  // lastAddr is the top of the address space: reads are still bounded by the block
  EXPECT_EQ(empty.at(m.addr(5)), Mapping::pattern(5));
  Reader huge {m.data(), std::numeric_limits<std::size_t>::max()};
  EXPECT_EQ(huge.at(m.addr(5)), Mapping::pattern(5));
  Reader nearTop {m.data(), std::numeric_limits<std::size_t>::max() - 5};
  EXPECT_EQ(nearTop.at(m.addr(7)), Mapping::pattern(7));
}

TEST_P(ReaderTest, TheTopOfTheAddressSpaceCannotBeReadAndDoesNotWrap) {
  if (!checks()) {
    GTEST_SKIP();
  }
  const uptr_t top {std::numeric_limits<uptr_t>::max()};
  Reader reader {reinterpret_cast<const void*>(top - 7), 8};
  for (uptr_t a {top - 7};; ++a) {
    EXPECT_FALSE(reader.at(a)) << a;
    if (a == top) {
      break;
    }
  }
  Reader single {reinterpret_cast<const void*>(top), 1};
  EXPECT_FALSE(single.at(top));
  Reader low {reinterpret_cast<const void*>(std::uintptr_t{0}), 8};
  EXPECT_FALSE(low.at(0));  // the null page
  EXPECT_FALSE(low.at(7));
}

TEST_P(ReaderTest, KernelAddressesCannotBeRead) {
  if (!checks()) {
    GTEST_SKIP();
  }
  for (const uptr_t a : {uptr_t{0xFFFF800000000000ULL}, uptr_t{0xFFFFFFFF80000000ULL}, uptr_t{0x0000800000000000ULL},
                         uptr_t{1}, uptr_t{4095}}) {
    Reader reader {reinterpret_cast<const void*>(a), 4};
    EXPECT_FALSE(reader.at(a)) << a;
  }
}

TEST_P(ReaderTest, BlockReturnsTheBytesUpToTheEndOfTheChunk) {
  Mapping m {{true, true}};
  Reader reader {m.at(100), 2 * pageSize - 100};
  const auto first {reader.block(m.addr(100))};
  ASSERT_TRUE(first);
  ASSERT_FALSE(first->empty());
  EXPECT_LE(first->size(), pageSize);
  for (std::size_t i {0}; i < first->size(); ++i) {
    ASSERT_EQ((*first)[i], Mapping::pattern(100 + i)) << i;
  }
  // the next block starts where this one ends
  const auto second {reader.block(m.addr(100 + first->size()))};
  ASSERT_TRUE(second);
  EXPECT_EQ((*second)[0], Mapping::pattern(100 + first->size()));
}

TEST_P(ReaderTest, BlocksCoverTheWholeRangeWithoutGapsOrOverlaps) {
  Mapping m {{true, true, true}};
  const std::size_t from {37}, length {3 * pageSize - 100};
  Reader reader {m.at(from), length};
  std::size_t done {0};
  while (done < length) {
    const auto run {reader.block(m.addr(from + done))};
    ASSERT_TRUE(run) << done;
    ASSERT_GT(run->size(), 0u);
    ASSERT_LE(run->size(), pageSize);
    for (std::size_t i {0}; i < run->size() && done + i < length; ++i) {
      ASSERT_EQ((*run)[i], Mapping::pattern(from + done + i)) << done + i;
    }
    done += run->size();
  }
}

TEST_P(ReaderTest, BlockOfAnUnreadablePageIsNothing) {
  if (!checks()) {
    GTEST_SKIP();
  }
  Mapping m {{true, false}};
  Reader reader {m.data(), m.size()};
  EXPECT_TRUE(reader.block(m.addr(10)));
  EXPECT_FALSE(reader.block(m.addr(pageSize + 10)));
  EXPECT_FALSE(reader.block(m.addr(pageSize)));
}

TEST_P(ReaderTest, AChunkNeverGoesOutsideTheRangeEvenWhenTheRestOfThePageIsReadable) {
  Mapping m {{true}};
  Reader reader {m.at(10), 20};
  const auto run {reader.block(m.addr(10))};
  ASSERT_TRUE(run);
  EXPECT_LE(run->size(), 20u);
}

////////////////////////////////////////////////////////////////////////////////
// Not for every mode
using ReaderModes = StateFixture;

TEST_F(ReaderModes, TheModeStaysWhenTheMemoryIsMerelyUnreadable) {
  Mapping m {{false, true}};
  Reader reader {m.data(), m.size()};
  EXPECT_FALSE(reader.at(m.addr(10)));
  EXPECT_EQ(memDump::detail::readMode, ReadMode::ProcessVm);  // an EFAULT is about the memory, not about the way
  EXPECT_FALSE(reader.unchecked());
}

TEST_F(ReaderModes, ThePipeModeStaysWhenTheMemoryIsMerelyUnreadable) {
  memDump::detail::readMode = ReadMode::Pipe;
  Mapping m {{false, true}};
  Reader reader {m.data(), m.size()};
  EXPECT_FALSE(reader.at(m.addr(10)));
  EXPECT_EQ(memDump::detail::readMode, ReadMode::Pipe);
  EXPECT_EQ(reader.at(m.addr(pageSize + 1)), Mapping::pattern(pageSize + 1));  // the pipe is usable again
  EXPECT_FALSE(reader.at(m.addr(10)));
  EXPECT_EQ(reader.at(m.addr(pageSize + 3)), Mapping::pattern(pageSize + 3));
}

TEST_F(ReaderModes, NoStaleBytesComeOutOfThePipeAfterAFailure) {
  // a failed write may leave bytes in the pipe: they must not be taken as the next chunk
  memDump::detail::readMode = ReadMode::Pipe;
  Mapping m {{true, false, true}};
  Reader reader {m.data(), m.size()};
  for (int round {0}; round < 20; ++round) {
    EXPECT_EQ(reader.at(m.addr(5)), Mapping::pattern(5)) << round;
    EXPECT_FALSE(reader.at(m.addr(pageSize + 5))) << round;
    EXPECT_EQ(reader.at(m.addr(2 * pageSize + 5)), Mapping::pattern(2 * pageSize + 5)) << round;
    EXPECT_EQ(reader.at(m.addr(pageSize - 1)), Mapping::pattern(pageSize - 1)) << round;
  }
}

TEST_F(ReaderModes, TwoReadersAreIndependent) {
  Mapping m {{true, false}};
  Reader a {m.data(), pageSize};
  Reader b {m.data() + pageSize, pageSize};
  EXPECT_EQ(a.at(m.addr(1)), Mapping::pattern(1));
  EXPECT_FALSE(b.at(m.addr(pageSize + 1)));
  EXPECT_EQ(a.at(m.addr(2)), Mapping::pattern(2));
}

TEST_F(ReaderModes, ReadsSurviveASignalThatInterruptsTheSystemCall) {
  // EINTR is retried: a timer signal firing all the time must not change what is read
  struct sigaction action {}, old {};
  action.sa_handler = [] (int) {};
  action.sa_flags = 0;  // no SA_RESTART
  sigemptyset(&action.sa_mask);
  ASSERT_EQ(::sigaction(SIGALRM, &action, &old), 0);
  itimerval timer {{0, 50}, {0, 50}};
  ::setitimer(ITIMER_REAL, &timer, nullptr);
  Mapping m {{true, true, true, true}};
  bool ok {true};
  for (const auto mode : checkedReadModes) {
    memDump::detail::readMode = mode;
    for (int round {0}; round < 50; ++round) {
      Reader reader {m.data(), m.size()};
      for (std::size_t i {0}; i < m.size(); i += 61) {
        ok = ok && reader.at(m.addr(i)) == Mapping::pattern(i);
      }
    }
  }
  const itimerval stop {};
  ::setitimer(ITIMER_REAL, &stop, nullptr);
  ::sigaction(SIGALRM, &old, nullptr);
  EXPECT_TRUE(ok);
}

TEST_F(ReaderModes, UncheckedReadsWhatIsThereDirectly) {
  memDump::detail::readMode = ReadMode::Unchecked;
  std::vector<byte_t> data {1, 2, 3, 4, 5};
  Reader reader {data.data(), data.size()};
  EXPECT_TRUE(reader.unchecked());
  EXPECT_EQ(reader.at(reinterpret_cast<uptr_t>(data.data()) + 3), 4);
  const auto run {reader.block(reinterpret_cast<uptr_t>(data.data()) + 1)};
  ASSERT_TRUE(run);
  EXPECT_EQ(run->size(), 4u);
  EXPECT_EQ((*run)[0], 2);
}

TEST_F(ReaderModes, ReadersAreNotUncheckedByDefault) {
  byte_t x {1};
  Reader reader {&x, 1};
  EXPECT_FALSE(reader.unchecked());
  EXPECT_EQ(reader.at(reinterpret_cast<uptr_t>(&x)), 1);
  EXPECT_FALSE(reader.unchecked());
}

////////////////////////////////////////////////////////////////////////////////
// In another process: filters and limits that cannot be undone
const char* skipText {"the sandbox does not allow a seccomp filter or the limit here"};

std::string readThrough(const Mapping& m) {
  Reader reader {m.data(), m.size()};
  std::string text;
  for (std::size_t offset {0}; offset < m.size(); offset += 251) {
    const auto b {reader.at(m.addr(offset))};
    text += b ? hexOf(*b, 2) : "??";
  }
  text += std::string{" mode="} + name(memDump::detail::readMode) + " unchecked=" + (reader.unchecked() ? "1" : "0");
  return text;
}

std::string expectedRead(const Mapping& m, const std::string& tail) {
  std::string text;
  for (std::size_t offset {0}; offset < m.size(); offset += 251) {
    const auto b {m.expected(offset)};
    text += b ? hexOf(*b, 2) : "??";
  }
  return text + tail;
}

TEST_F(ReaderModes, WhenProcessVmReadvIsForbiddenThePipeTakesOver) {
  Mapping m {{true, false, true, true}};
  ChildOptions options;
  options.denyProcessVm = true;
  const auto result {runInChild([&] { return readThrough(m); }, options)};
  if (result.skipped) GTEST_SKIP() << skipText;
  ASSERT_TRUE(result.exited) << "signal " << result.status;
  EXPECT_EQ(result.output, expectedRead(m, " mode=Pipe unchecked=0"));
}

TEST_F(ReaderModes, WhenProcessVmReadvDoesNotExistThePipeTakesOver) {
  Mapping m {{true, false, true, true}};
  ChildOptions options;
  options.denyProcessVm = true;
  options.processVmError = ENOSYS;
  const auto result {runInChild([&] { return readThrough(m); }, options)};
  if (result.skipped) GTEST_SKIP() << skipText;
  ASSERT_TRUE(result.exited);
  EXPECT_EQ(result.output, expectedRead(m, " mode=Pipe unchecked=0"));
}

TEST_F(ReaderModes, WhenProcessVmReadvReportsAccessDeniedThePipeTakesOver) {
  Mapping m {{true, true}};
  ChildOptions options;
  options.denyProcessVm = true;
  options.processVmError = EACCES;
  const auto result {runInChild([&] { return readThrough(m); }, options)};
  if (result.skipped) GTEST_SKIP() << skipText;
  ASSERT_TRUE(result.exited);
  EXPECT_EQ(result.output, expectedRead(m, " mode=Pipe unchecked=0"));
}

TEST_F(ReaderModes, WhenNothingCanProbeTheMemoryItIsReadDirectly) {
  Mapping m {{true, true, true}};  // only readable memory: an unchecked read of the rest would crash
  ChildOptions options;
  options.denyProcessVm = true;
  options.denyPipeWrite = true;
  const auto result {runInChild([&] { return readThrough(m); }, options)};
  if (result.skipped) GTEST_SKIP() << skipText;
  ASSERT_TRUE(result.exited) << "signal " << result.status;
  EXPECT_EQ(result.output, expectedRead(m, " mode=Unchecked unchecked=1"));
}

TEST_F(ReaderModes, AFailureOfAnotherKindDoesNotLowerTheMode) {
  // EFAULT, from the unreadable page, is not a reason to give up on process_vm_readv
  Mapping m {{false, true}};
  const auto result {runInChild([&] { return readThrough(m); })};
  ASSERT_TRUE(result.exited);
  EXPECT_EQ(result.output, expectedRead(m, " mode=ProcessVm unchecked=0"));
}

TEST_F(ReaderModes, ResetMemoryProbingTriesTheBetterWayAgain) {
  Mapping m {{true, true}};
  ChildOptions options;
  options.denyProcessVm = true;
  const auto result {runInChild([&] {
    std::string text {readThrough(m)};
    text += " | ";
    memDump::resetMemoryProbing();
    text += name(memDump::detail::readMode);
    text += " | ";
    text += readThrough(m);  // the filter is still there: back to the pipe
    return text;
  }, options)};
  if (result.skipped) GTEST_SKIP() << skipText;
  ASSERT_TRUE(result.exited);
  const std::string once {expectedRead(m, " mode=Pipe unchecked=0")};
  EXPECT_EQ(result.output, once + " | ProcessVm | " + once);
}

TEST_F(ReaderModes, WithoutFileDescriptorsOnlyThatReaderIsUnchecked) {
  // the pipe cannot be made: the reader reads directly, and says so; the mode of the program
  // is not lowered, as the shortage may be over for the next dump
  Mapping m {{true, true}};
  ChildOptions options;
  options.maxOpenFiles = 3;  // the descriptors 0, 1 and 2 are all there is
  const auto result {runInChild([&] {
    memDump::detail::readMode = ReadMode::Pipe;
    std::string text {readThrough(m)};
    text += " | ";
    memDump::detail::readMode = ReadMode::Pipe;
    Reader again {m.data(), m.size()};
    text += again.at(m.addr(3)) ? "read" : "none";
    text += std::string{" "} + name(memDump::detail::readMode);
    return text;
  }, options)};
  if (result.skipped) GTEST_SKIP() << skipText;
  ASSERT_TRUE(result.exited) << "signal " << result.status;
  EXPECT_EQ(result.output, expectedRead(m, " mode=Pipe unchecked=1") + " | read Pipe");
}

TEST_F(ReaderModes, WithoutFileDescriptorsProcessVmReadvIsStillUsed) {
  Mapping m {{true, false, true}};
  ChildOptions options;
  options.maxOpenFiles = 3;
  const auto result {runInChild([&] { return readThrough(m); }, options)};
  if (result.skipped) GTEST_SKIP() << skipText;
  ASSERT_TRUE(result.exited);
  EXPECT_EQ(result.output, expectedRead(m, " mode=ProcessVm unchecked=0"));
}
}  // namespace
