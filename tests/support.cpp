//
// support.cpp
//
#include "support.h"

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

namespace mdt {
namespace {
#if defined(__x86_64__)
constexpr std::uint32_t nativeArch {AUDIT_ARCH_X86_64};
#elif defined(__aarch64__)
constexpr std::uint32_t nativeArch {AUDIT_ARCH_AARCH64};
#else
constexpr std::uint32_t nativeArch {0};  // no filter: the tests that need one are skipped
#endif

// A seccomp filter for what the options ask. false if it cannot be installed here
bool installFilter(const ChildOptions& options) {
  if (!options.denyProcessVm && !options.killOnProcessVm && !options.denyPipeWrite) {
    return true;
  }
  if (nativeArch == 0) {
    return false;
  }
  std::vector<sock_filter> f;
  const auto stmt = [&] (std::uint16_t code, std::uint32_t k) { f.push_back(BPF_STMT(code, k)); };
  const auto jump = [&] (std::uint16_t code, std::uint32_t k, std::uint8_t jt, std::uint8_t jf) {
    f.push_back(BPF_JUMP(code, k, jt, jf));
  };
  stmt(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, arch));
  jump(BPF_JMP | BPF_JEQ | BPF_K, nativeArch, 1, 0);
  stmt(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);  // another architecture: not our business
  stmt(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr));
  if (options.denyProcessVm || options.killOnProcessVm) {
    jump(BPF_JMP | BPF_JEQ | BPF_K, static_cast<std::uint32_t>(SYS_process_vm_readv), 0, 1);
    if (options.killOnProcessVm) {
      stmt(BPF_RET | BPF_K, SECCOMP_RET_KILL);
    } else {
      const int error {options.processVmError != 0 ? options.processVmError : EPERM};
      stmt(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | static_cast<std::uint32_t>(error));
    }
  }
  if (options.denyPipeWrite) {
    jump(BPF_JMP | BPF_JEQ | BPF_K, static_cast<std::uint32_t>(SYS_write), 0, 3);
    stmt(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0]));
    jump(BPF_JMP | BPF_JGT | BPF_K, 2, 0, 1);
    stmt(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM);
  }
  stmt(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);

  sock_fprog program {static_cast<unsigned short>(f.size()), f.data()};
  if (::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
    return false;
  }
  return ::prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) == 0;
}

void writeAll(const int fd, const std::string& text) {
  for (std::size_t done {0}; done < text.size();) {
    const ssize_t n {::write(fd, text.data() + done, text.size() - done)};
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return;
    }
    done += static_cast<std::size_t>(n);
  }
}
}  // namespace

ChildResult runInChild(const std::function<std::string()>& fn, const ChildOptions& options) {
  ChildResult result;
  int fds[2];
  if (::pipe2(fds, O_CLOEXEC) != 0) {
    return result;
  }
  std::cout.flush();
  std::cerr.flush();
  const pid_t pid {::fork()};
  if (pid < 0) {
    ::close(fds[0]);
    ::close(fds[1]);
    return result;
  }
  if (pid == 0) {
    // The child. The report goes through descriptor 1, which stays valid under every filter and
    // limit of the options: a filter can forbid writing to descriptors above 2
    if (fds[1] != options.reportFd) {
      ::dup2(fds[1], options.reportFd);
      ::close(fds[1]);
    }
    ::close(fds[0]);
    if (options.maxOpenFiles) {
      const rlimit limit {*options.maxOpenFiles, *options.maxOpenFiles};
      if (::setrlimit(RLIMIT_NOFILE, &limit) != 0) {
        ::_exit(77);
      }
    }
    if (!installFilter(options)) {
      ::_exit(77);
    }
    std::string text;
    try {
      text = fn();
    } catch (...) {
      ::_exit(78);
    }
    writeAll(options.reportFd, text);
    ::_exit(0);
  }
  ::close(fds[1]);
  result.started = true;
  char buffer[4096];
  for (;;) {
    const ssize_t n {::read(fds[0], buffer, sizeof buffer)};
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      break;
    }
    result.output.append(buffer, static_cast<std::size_t>(n));
  }
  ::close(fds[0]);
  int status {0};
  while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
  if (WIFEXITED(status)) {
    result.exited = true;
    result.status = WEXITSTATUS(status);
    result.skipped = result.status == 77;
  } else if (WIFSIGNALED(status)) {
    result.status = WTERMSIG(status);
  }
  return result;
}
}  // namespace mdt
