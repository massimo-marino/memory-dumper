//
// test_color.cpp
//
// Auto colours: a standard stream that is a terminal, with an environment that allows colours.
// Each case runs in another process, with the descriptors and the environment it needs
//
#include "support.h"

#include <fcntl.h>
#include <termios.h>

namespace {
using namespace mdt;
using Color = StateFixture;

// A pseudo-terminal: what is written to the slave can be read from the master
class Pty {
public:
  Pty() {
    master_ = ::posix_openpt(O_RDWR | O_NOCTTY);
    if (master_ < 0 || ::grantpt(master_) != 0 || ::unlockpt(master_) != 0) {
      return;
    }
    const char* path {::ptsname(master_)};
    if (path == nullptr) {
      return;
    }
    slave_ = ::open(path, O_RDWR | O_NOCTTY);
    if (slave_ >= 0) {
      termios t {};
      ::tcgetattr(slave_, &t);
      ::cfmakeraw(&t);  // no translation of the newlines
      ::tcsetattr(slave_, TCSANOW, &t);
    }
    ::fcntl(master_, F_SETFL, ::fcntl(master_, F_GETFL) | O_NONBLOCK);
  }
  ~Pty() {
    if (master_ >= 0) ::close(master_);
    if (slave_ >= 0) ::close(slave_);
  }
  Pty(const Pty&) = delete;
  Pty& operator=(const Pty&) = delete;
  bool ok() const { return master_ >= 0 && slave_ >= 0; }
  int master() const { return master_; }
  int slave() const { return slave_; }

  std::string drain() const {
    std::string text;
    char buffer[4096];
    for (;;) {
      const ssize_t n {::read(master_, buffer, sizeof buffer)};
      if (n <= 0) break;
      text.append(buffer, static_cast<std::size_t>(n));
    }
    return text;
  }

private:
  int master_ {-1};
  int slave_ {-1};
};

struct Setup {
  bool stdoutTty {false};
  bool stderrTty {false};
  const char* noColor {nullptr};  // nullptr: the variable is not set
  const char* term {"xterm"};
};

// Runs 'body' in a child whose descriptors 1 and 2 and whose environment are the setup, and
// returns what the body returns
std::string inChild(const Pty& pty, const Setup& setup, const std::function<std::string()>& body) {
  ChildOptions options;
  options.reportFd = 9;
  const auto result {runInChild([&] {
    if (setup.stdoutTty) ::dup2(pty.slave(), 1); else ::dup2(::open("/dev/null", O_WRONLY), 1);
    if (setup.stderrTty) ::dup2(pty.slave(), 2); else ::dup2(::open("/dev/null", O_WRONLY), 2);
    if (setup.noColor) ::setenv("NO_COLOR", setup.noColor, 1); else ::unsetenv("NO_COLOR");
    if (setup.term) ::setenv("TERM", setup.term, 1); else ::unsetenv("TERM");
    memDump::setColorMode(memDump::ColorMode::Auto);
    return body();
  }, options)};
  if (!result.exited || result.status != 0) {
    return "child failed: " + std::to_string(result.status);
  }
  return result.output;
}

std::string allThree() {
  return std::string{"out="} + (memDump::useColor(std::cout) ? "1" : "0") + " err=" + (memDump::useColor(std::cerr) ? "1" : "0") +
         " log=" + (memDump::useColor(std::clog) ? "1" : "0");
}

#define NEED_PTY() Pty pty; if (!pty.ok()) GTEST_SKIP() << "no pseudo-terminal here"

TEST_F(Color, TerminalsWithACleanEnvironmentGetColours) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true}, allThree), "out=1 err=1 log=1");
}

TEST_F(Color, OnlyTheStreamThatIsATerminalGetsColours) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, false}, allThree), "out=1 err=0 log=0");
  EXPECT_EQ(inChild(pty, {false, true}, allThree), "out=0 err=1 log=1");
  EXPECT_EQ(inChild(pty, {false, false}, allThree), "out=0 err=0 log=0");
}

TEST_F(Color, NoColorSetToAnythingButEmptyTurnsThemOff) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true, "1"}, allThree), "out=0 err=0 log=0");
  EXPECT_EQ(inChild(pty, {true, true, "0"}, allThree), "out=0 err=0 log=0");
  EXPECT_EQ(inChild(pty, {true, true, "anything"}, allThree), "out=0 err=0 log=0");
  EXPECT_EQ(inChild(pty, {true, true, " "}, allThree), "out=0 err=0 log=0");
}

TEST_F(Color, NoColorEmptyOrUnsetDoesNotMatter) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true, ""}, allThree), "out=1 err=1 log=1");
  EXPECT_EQ(inChild(pty, {true, true, nullptr}, allThree), "out=1 err=1 log=1");
}

TEST_F(Color, ADumbTerminalGetsNoColours) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true, nullptr, "dumb"}, allThree), "out=0 err=0 log=0");
}

TEST_F(Color, OtherTermValuesAndNoTermGetColours) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true, nullptr, "xterm-256color"}, allThree), "out=1 err=1 log=1");
  EXPECT_EQ(inChild(pty, {true, true, nullptr, "linux"}, allThree), "out=1 err=1 log=1");
  EXPECT_EQ(inChild(pty, {true, true, nullptr, nullptr}, allThree), "out=1 err=1 log=1");
  EXPECT_EQ(inChild(pty, {true, true, nullptr, ""}, allThree), "out=1 err=1 log=1");
  EXPECT_EQ(inChild(pty, {true, true, nullptr, "dumber"}, allThree), "out=1 err=1 log=1");
}

TEST_F(Color, AlwaysAndNeverIgnoreTheTerminal) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true}, [] {
    memDump::setColorMode(memDump::ColorMode::Never);
    return allThree();
  }), "out=0 err=0 log=0");
  EXPECT_EQ(inChild(pty, {false, false, "1", "dumb"}, [] {
    memDump::setColorMode(memDump::ColorMode::Always);
    return allThree();
  }), "out=1 err=1 log=1");
}

TEST_F(Color, AStandardStreamWhoseBufferWasReplacedIsNotATerminal) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true}, [] {
    std::ostringstream other;
    auto* oldOut {std::cout.rdbuf(other.rdbuf())};
    auto* oldErr {std::cerr.rdbuf(other.rdbuf())};
    auto* oldLog {std::clog.rdbuf(other.rdbuf())};
    const std::string replaced {allThree()};
    std::cout.rdbuf(oldOut);
    std::cerr.rdbuf(oldErr);
    std::clog.rdbuf(oldLog);
    memDump::setColorMode(memDump::ColorMode::Auto);  // the first answer was cached: ask again
    return replaced + " | " + allThree();
  }), "out=0 err=0 log=0 | out=1 err=1 log=1");
}

TEST_F(Color, EachStandardStreamIsLookedAtOnItsOwn) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true}, [] {
    std::ostringstream other;
    auto* oldOut {std::cout.rdbuf(other.rdbuf())};
    const std::string text {allThree()};
    std::cout.rdbuf(oldOut);
    return text;
  }), "out=0 err=1 log=1");
}

TEST_F(Color, AnotherStreamOnTheTerminalIsNotColoured) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true}, [] {
    std::ostream same {std::cout.rdbuf()};  // the same buffer, another stream
    std::ostringstream string;
    return std::string{memDump::useColor(same) ? "1" : "0"} + (memDump::useColor(string) ? "1" : "0");
  }), "00");
}

TEST_F(Color, TheAnswerIsKeptUntilSetColorModeIsCalled) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, true}, [] {
    std::string text {allThree()};
    ::setenv("NO_COLOR", "1", 1);
    text += " | " + allThree();  // the environment changed, the answer did not
    memDump::setColorMode(memDump::ColorMode::Auto);
    text += " | " + allThree();
    ::unsetenv("NO_COLOR");
    text += " | " + allThree();  // cached again
    memDump::setColorMode(memDump::ColorMode::Auto);
    text += " | " + allThree();
    return text;
  }), "out=1 err=1 log=1 | out=1 err=1 log=1 | out=0 err=0 log=0 | out=0 err=0 log=0 | out=1 err=1 log=1");
}

TEST_F(Color, TheTerminalIsAskedAboutAtTheFirstUseOfEachStream) {
  NEED_PTY();
  EXPECT_EQ(inChild(pty, {true, false}, [&] {
    std::string text {memDump::useColor(std::cout) ? "1" : "0"};
    ::dup2(::open("/dev/null", O_WRONLY), 1);  // no longer a terminal: not looked at again
    text += memDump::useColor(std::cout) ? "1" : "0";
    memDump::setColorMode(memDump::ColorMode::Auto);
    text += memDump::useColor(std::cout) ? "1" : "0";
    return text;
  }), "110");
}

TEST_F(Color, ADumpToATerminalIsColouredAndToAPipeIsNot) {
  NEED_PTY();
  const auto dump = [&] {
    int x {0x01234567};
    memDump::dumpMemory(&x);
    memDump::dumpMemory(&x, 40);  // some bytes cannot be read? no: the stack goes on; still colours
    std::cout.flush();
    return pty.drain();
  };
  const std::string onTty {inChild(pty, {true, false}, dump)};
  EXPECT_NE(onTty.find("\033[1;31m"), std::string::npos) << onTty.substr(0, 200);
  EXPECT_NE(onTty.find("\033[0m"), std::string::npos);
  EXPECT_EQ(onTty.find("child failed"), std::string::npos);
  const std::string onPipe {inChild(pty, {false, false}, dump)};
  EXPECT_EQ(onPipe, "");  // the pipe is /dev/null: nothing reaches the terminal, and nothing has colours to show
}

TEST_F(Color, ADumpToCerrIsColouredWhenCerrIsATerminal) {
  NEED_PTY();
  const std::string text {inChild(pty, {false, true}, [&] {
    int x {1};
    memDump::dumpMemory(&x, std::cerr);
    memDump::dumpMemory(&x, std::cout);  // stdout is not a terminal: plain, and it goes nowhere
    return pty.drain();
  })};
  EXPECT_NE(text.find("\033[1;31m"), std::string::npos);
  EXPECT_NE(text.find("Type int of 4 bytes"), std::string::npos);
  EXPECT_EQ(text.find("Type int of 4 bytes", text.find("Type int of 4 bytes") + 1), std::string::npos);  // only one dump here
}
}  // namespace
