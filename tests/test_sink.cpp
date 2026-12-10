//
// test_sink.cpp
//
// The Sink: the text of a dump is formatted by hand into a buffer and written in pieces
//
#include "support.h"

#include <iomanip>

namespace {
using namespace mdt;
using memDump::detail::Sink;

// A stream buffer that records how the text arrives, and can be made to fail
class RecordingBuf : public std::streambuf {
public:
  std::string text;
  std::vector<std::size_t> writes;  // the size of each write
  int syncs {0};
  std::size_t failAfter {static_cast<std::size_t>(-1)};  // bytes accepted before every write fails

protected:
  std::streamsize xsputn(const char* s, std::streamsize n) override {
    if (text.size() >= failAfter) {
      return 0;
    }
    std::size_t accept {static_cast<std::size_t>(n)};
    if (text.size() + accept > failAfter) {
      accept = failAfter - text.size();
    }
    text.append(s, accept);
    writes.push_back(accept);
    return static_cast<std::streamsize>(accept);
  }
  int_type overflow(int_type c) override {
    if (c == traits_type::eof()) {
      return traits_type::not_eof(c);
    }
    char ch {static_cast<char>(c)};
    return xsputn(&ch, 1) == 1 ? c : traits_type::eof();
  }
  int sync() override { ++syncs; return 0; }
};

TEST(Sink, WritesNothingUntilItIsFinished) {
  std::ostringstream os;
  Sink sink {os};
  sink.put("abc");
  sink.put('d');
  sink.put(3, 'e');
  EXPECT_TRUE(os.str().empty());
  EXPECT_TRUE(sink.finish());
  EXPECT_EQ(os.str(), "abcdeee");
}

TEST(Sink, EmptySink) {
  std::ostringstream os;
  Sink sink {os};
  EXPECT_TRUE(sink.finish());
  EXPECT_TRUE(os.str().empty());
}

TEST(Sink, PutOverloads) {
  std::ostringstream os;
  Sink sink {os};
  sink.put(std::string_view{});
  sink.put(0, 'x');
  sink.put("");
  sink.put('\0');
  sink.put("a\0b");  // the length of the literal's text ends at the NUL: "a"
  sink.put(std::string_view{"a\0b", 3});
  EXPECT_TRUE(sink.finish());
  EXPECT_EQ(os.str(), std::string("\0a", 2) + std::string("a\0b", 3));
}

TEST(Sink, Decimal) {
  const auto text = [] (std::size_t v) {
    std::ostringstream os;
    Sink sink {os};
    sink.decimal(v);
    sink.finish();
    return os.str();
  };
  EXPECT_EQ(text(0), "0");
  EXPECT_EQ(text(1), "1");
  EXPECT_EQ(text(9), "9");
  EXPECT_EQ(text(10), "10");
  EXPECT_EQ(text(1234567890), "1234567890");
  EXPECT_EQ(text(std::numeric_limits<std::size_t>::max()), std::to_string(std::numeric_limits<std::size_t>::max()));
  EXPECT_EQ(text(std::numeric_limits<std::size_t>::max() - 1), std::to_string(std::numeric_limits<std::size_t>::max() - 1));
}

TEST(Sink, ByteIsTwoUppercaseHexDigits) {
  std::ostringstream os;
  Sink sink {os};
  for (int b {0}; b < 256; ++b) {
    sink.byte(static_cast<byte_t>(b));
  }
  sink.finish();
  std::string expected;
  for (int b {0}; b < 256; ++b) {
    expected += hexOf(static_cast<std::uintmax_t>(b), 2);
  }
  EXPECT_EQ(os.str(), expected);
}

TEST(Sink, HexPadsToTheDigitsAskedForButNeverCutsANumber) {
  const auto text = [] (memDump::uptr_t v, int digits) {
    std::ostringstream os;
    Sink sink {os};
    sink.hex(v, digits);
    sink.finish();
    return os.str();
  };
  EXPECT_EQ(text(0, 1), "0");
  EXPECT_EQ(text(0, 4), "0000");
  EXPECT_EQ(text(0xF, 1), "F");
  EXPECT_EQ(text(0x10, 1), "10");
  EXPECT_EQ(text(0xABC, 1), "ABC");
  EXPECT_EQ(text(0xABC, 2), "ABC");
  EXPECT_EQ(text(0xABC, 6), "000ABC");
  EXPECT_EQ(text(0xDEADBEEF, 16), "00000000DEADBEEF");
  EXPECT_EQ(text(std::numeric_limits<memDump::uptr_t>::max(), 16), "FFFFFFFFFFFFFFFF");
  EXPECT_EQ(text(std::numeric_limits<memDump::uptr_t>::max(), 1), "FFFFFFFFFFFFFFFF");
  EXPECT_EQ(text(std::numeric_limits<memDump::uptr_t>::max(), 20), "0000FFFFFFFFFFFFFFFF");
  EXPECT_EQ(text(0x8000000000000000ULL, 1), "8000000000000000");
  EXPECT_EQ(text(1, 0), "1");
}

TEST(Sink, FlushIfFullDoesNothingWhileTheBufferIsSmall) {
  RecordingBuf buf;
  std::ostream os {&buf};
  Sink sink {os};
  sink.put(std::string(1000, 'a'));
  EXPECT_TRUE(sink.flushIfFull());
  EXPECT_TRUE(buf.text.empty());
}

TEST(Sink, FlushIfFullWritesWhenTheBufferIsBig) {
  RecordingBuf buf;
  std::ostream os {&buf};
  Sink sink {os};
  sink.put(std::string(64 * 1024, 'a'));
  EXPECT_TRUE(sink.flushIfFull());
  EXPECT_EQ(buf.text.size(), 64u * 1024);
  sink.put("tail");
  EXPECT_TRUE(sink.flushIfFull());  // small again: the buffer was emptied
  EXPECT_EQ(buf.text.size(), 64u * 1024);
  EXPECT_TRUE(sink.finish());
  EXPECT_EQ(buf.text.size(), 64u * 1024 + 4);
}

TEST(Sink, JustBelowTheThresholdIsNotWritten) {
  RecordingBuf buf;
  std::ostream os {&buf};
  Sink sink {os};
  sink.put(std::string(64 * 1024 - 1, 'a'));
  EXPECT_TRUE(sink.flushIfFull());
  EXPECT_TRUE(buf.text.empty());
}

TEST(Sink, ABigTextArrivesCompleteAndInOrder) {
  std::string big;
  for (int i {0}; i < 300000; ++i) {
    big.push_back(static_cast<char>('a' + i % 26));
  }
  std::ostringstream os;
  Sink sink {os};
  for (std::size_t i {0}; i < big.size(); i += 1000) {
    sink.put(std::string_view{big}.substr(i, 1000));
    ASSERT_TRUE(sink.flushIfFull());
  }
  EXPECT_TRUE(sink.finish());
  EXPECT_EQ(os.str(), big);
}

TEST(Sink, TheStreamIsFlushedAtTheEnd) {
  RecordingBuf buf;
  std::ostream os {&buf};
  Sink sink {os};
  sink.put("x");
  const int before {buf.syncs};
  EXPECT_TRUE(sink.finish());
  EXPECT_GT(buf.syncs, before);
  EXPECT_EQ(buf.text, "x");
}

TEST(Sink, AFailedStreamIsReported) {
  std::ostringstream os;
  os.setstate(std::ios::badbit);
  Sink sink {os};
  sink.put("abc");
  EXPECT_FALSE(sink.finish());
  EXPECT_TRUE(os.str().empty());
}

TEST(Sink, AStreamThatFailsInTheMiddleIsReported) {
  RecordingBuf buf;
  buf.failAfter = 100;
  std::ostream os {&buf};
  Sink sink {os};
  sink.put(std::string(64 * 1024, 'a'));
  EXPECT_FALSE(sink.flushIfFull());  // the caller stops formatting
  EXPECT_EQ(buf.text.size(), 100u);
  sink.put("more");
  EXPECT_FALSE(sink.finish());
}

TEST(Sink, AStreamWithExceptionsThrowsFromTheWriteAndTheSinkCanBeDestroyed) {
  RecordingBuf buf;
  buf.failAfter = 0;
  std::ostream os {&buf};
  os.exceptions(std::ios::badbit);
  {
    Sink sink {os};
    sink.put("abc");
    EXPECT_THROW(sink.finish(), std::ios_base::failure);
  }
  SUCCEED();
}

TEST(Sink, TheFormattingOfTheStreamIsNotUsed) {
  std::ostringstream os;
  os << std::setw(30) << std::setfill('#') << std::hex << std::showbase << std::left;
  Sink sink {os};
  sink.put("abc");
  sink.decimal(42);
  sink.hex(0xAB, 4);
  sink.byte(0x5);
  sink.finish();
  EXPECT_EQ(os.str(), "abc4200AB05");
}

TEST(Sink, ConstantsOfTheBuffer) {
  // 64 KiB pieces, with room for what is added after the last check
  RecordingBuf buf;
  std::ostream os {&buf};
  Sink sink {os};
  sink.put(std::string(64 * 1024 + 500, 'z'));
  EXPECT_TRUE(sink.flushIfFull());
  ASSERT_EQ(buf.writes.size(), 1u);
  EXPECT_EQ(buf.writes[0], 64u * 1024 + 500);
}
}  // namespace
