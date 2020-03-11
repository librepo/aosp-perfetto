/*
 * Copyright (C) 2018 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "perfetto/ext/base/subprocess.h"

#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <thread>

#include "perfetto/base/build_config.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {
namespace base {

bool Subprocess::Call() {
  BuildArgv();

  // Setup the pipes for stdin/err redirection.
  stdin_pipe_ = base::Pipe::Create(base::Pipe::kWrNonBlock);
  stdouterr_pipe_ = base::Pipe::Create(base::Pipe::kRdNonBlock);

  // Spawn the child process that will exec().
  pid_t pid = fork();
  PERFETTO_CHECK(pid >= 0);
  if (pid == 0) {
    // Close the parent-ends of the pipes.
    stdin_pipe_.wr.reset();
    stdouterr_pipe_.rd.reset();
    ChildProcess();
    // ChildProcess() doesn't return, not even in case of failures.
  }

  // Close the child-end of the pipes.
  stdouterr_pipe_.wr.reset();

  // Deliberately NOT closing the stdin_pipe_.rd. This is to avoid crashing
  // with a SIGPIPE if the process exits without consuming its stdin, while
  // the parent tries to write() on the other end of the stdin pipe.

  status = kRunning;

  const bool has_timeout = this->timeout_ms > 0;
  timed_out_ = false;
  auto deadline = base::TimeMillis(0);
  if (has_timeout)
    deadline = base::GetWallTimeMs() + base::TimeMillis(this->timeout_ms);

  exit_status_pipe_ = base::Pipe::Create(base::Pipe::kRdNonBlock);
  std::thread thd([pid, this] {
    int pid_stat = -1;
    int wait_res = PERFETTO_EINTR(waitpid(pid, &pid_stat, 0));
    PERFETTO_CHECK(wait_res == pid);
    base::ignore_result(PERFETTO_EINTR(
        write(*exit_status_pipe_.wr, &pid_stat, sizeof(pid_stat))));
    exit_status_pipe_.wr.reset();
  });

  // Loop until:
  // 1. There is data to read from stdout/stderr.
  // OR
  // 2. The process is running.
  // Note that the the two events can happen arbitrary order. Most notably:
  // after the process exits, there might be still data in the pipe buffer.
  //
  // Don't wait on the stdin to be fully written. The child process
  // might exit prematurely (or crash). If that happen we can end up in a
  // state where the write(stdin_pipe_.wr) will never unblock.
  while (exit_status_pipe_.rd || stdouterr_pipe_.rd) {
    struct pollfd fds[3]{};
    size_t num_fds = 0;
    if (exit_status_pipe_.rd) {
      fds[num_fds].fd = *exit_status_pipe_.rd;
      fds[num_fds].events = POLLIN;
      num_fds++;
    }
    if (stdouterr_pipe_.rd) {
      fds[num_fds].fd = *stdouterr_pipe_.rd;
      fds[num_fds].events = POLLIN;
      num_fds++;
    }
    if (stdin_pipe_.wr) {
      fds[num_fds].fd = *stdin_pipe_.wr;
      fds[num_fds].events = POLLOUT;
      num_fds++;
    }

    // Check if we are below the timeout and update the select timeout to
    // the time remaining.
    int poll_timeout_ms = -1;
    if (has_timeout) {
      poll_timeout_ms = static_cast<int>((deadline - GetWallTimeMs()).count());
      if (poll_timeout_ms <= 0) {
        // If the process timed out, send a SIGKILL but then *wait* for its
        // for its termination (hence the reset to -1). We can't just leave the
        // process hanging in a rush otherwise it willl become a zombie.
        poll_timeout_ms = -1;  // -1 = blocking poll() with no timeout.
        if (!timed_out_) {
          timed_out_ = true;
          kill(pid, SIGKILL);
        }
      }
    }

    if (num_fds > 0) {
      PERFETTO_DLOG("Subprocess poll(): nfd=%zu s=%d i=%d, o=%d, timeout=%d",
                    num_fds, *exit_status_pipe_.rd, *stdin_pipe_.wr,
                    *stdouterr_pipe_.rd, poll_timeout_ms);
      auto poll_res = PERFETTO_EINTR(
          poll(fds, static_cast<nfds_t>(num_fds), poll_timeout_ms));
      PERFETTO_CHECK(poll_res >= 0);
      if (poll_res == 0)
        continue;  // Timeout. Repeat, the timeout logic will pick it up.
      TryReadStdoutAndErr();
      TryPushStdin();
      TryReadExitStatus();
    }
  }  // for(;;)

  thd.join();

  return this->status == kExited && this->returncode == 0;
}

void Subprocess::TryReadExitStatus() {
  if (!exit_status_pipe_.rd)
    return;

  int pid_stat = -1;
  int64_t rsize = read(*exit_status_pipe_.rd, &pid_stat, sizeof(pid_stat));
  if (rsize < 0 && (errno == EAGAIN || errno == EINTR))
    return;

  if (rsize > 0) {
    PERFETTO_CHECK(rsize == sizeof(pid_stat));
  } else if (rsize < 0) {
    PERFETTO_PLOG("Subprocess read(exit_status_pipe_) failed");
  }
  exit_status_pipe_.rd.reset();

  if (WIFEXITED(pid_stat)) {
    this->returncode = WEXITSTATUS(pid_stat);
    this->status = kExited;
  } else if (WIFSIGNALED(pid_stat)) {
    this->returncode = 128 + WTERMSIG(pid_stat);  // Follow bash convention.
    this->status = kSignalled;
  }

  if (timed_out_)
    this->status = kTimedOut;
}

// If the stidn pipe is still open, push input data and close it at the end.
void Subprocess::TryPushStdin() {
  if (!stdin_pipe_.wr)
    return;

  PERFETTO_DCHECK(input.size() == 0 || input_written_ < input.size());
  if (input.size()) {
    int64_t wsize = write(*stdin_pipe_.wr, &input[input_written_],
                          input.size() - input_written_);
    if (wsize < 0 && (errno == EAGAIN || errno == EINTR))
      return;

    if (wsize >= 0) {
      // Whether write() can return 0 is one of the greatest mysteries of UNIX.
      // Just ignore it.
      input_written_ += static_cast<size_t>(wsize);
    } else {
      PERFETTO_PLOG("Subprocess write(stdin) failed");
      stdin_pipe_.wr.reset();
    }
  }
  PERFETTO_DCHECK(input_written_ <= input.size());
  if (input_written_ == input.size())
    stdin_pipe_.wr.reset();  // Close stdin.
}

void Subprocess::TryReadStdoutAndErr() {
  if (!stdouterr_pipe_.rd)
    return;
  char buf[4096];
  int64_t rsize = read(*stdouterr_pipe_.rd, buf, sizeof(buf));
  if (rsize < 0 && (errno == EAGAIN || errno == EINTR))
    return;

  if (rsize > 0) {
    output_.append(buf, static_cast<size_t>(rsize));
  } else if (rsize == 0 /* EOF */) {
    stdouterr_pipe_.rd.reset();
  } else {
    PERFETTO_PLOG("Subprocess read(stdout/err) failed");
    stdouterr_pipe_.rd.reset();
  }
}

void Subprocess::ChildProcess() const {
  // Create a copy of the original stderr so we can use it for reporting
  // errors while setting up the pipes.
  int parent_stderr = dup(STDERR_FILENO);

  auto die = [parent_stderr](const char* err) __attribute__((noreturn)) {
    base::ignore_result(write(parent_stderr, err, strlen(err)));
    base::ignore_result(write(parent_stderr, "\n\0", 2));
    // From https://www.gnu.org/software/libc/manual/html_node/Exit-Status.html
    // "In particular, the value 128 is used to indicate failure to execute
    // another program in a subprocess. This convention is not universally
    // obeyed, but it is a good idea to follow it in your programs."
    _exit(128);
  };

  auto set_fd_close_on_exec = [&die](int fd, bool close_on_exec) {
    int flags = fcntl(fd, F_GETFD, 0);
    if (flags < 0)
      die("fcntl(F_GETFD) failed");
    flags = close_on_exec ? (flags | FD_CLOEXEC) : (flags & ~FD_CLOEXEC);
    if (fcntl(fd, F_SETFD, flags) < 0)
      die("fcntl(F_SETFD) failed");
  };

  // parent_stderr is only used for die() messages before execing. It shouldn't
  // outlive the exec.
  set_fd_close_on_exec(parent_stderr, true);

  if ((dup2(*stdin_pipe_.rd, STDIN_FILENO) == -1))
    die("Failed to dup2(STDIN)");

  switch (this->stdout_mode) {
    case kInherit:
      break;
    case kDevNull: {
      if ((dup2(open("/dev/null", O_RDWR), STDOUT_FILENO) == -1))
        die("Failed to dup2(STDOUT)");
      break;
    }
    case kPipe:
      if ((dup2(*stdouterr_pipe_.wr, STDOUT_FILENO) == -1))
        die("Failed to dup2(STDOUT)");
      break;
  }

  switch (this->stderr_mode) {
    case kInherit:
      break;
    case kDevNull: {
      if ((dup2(open("/dev/null", O_RDWR), STDERR_FILENO) == -1))
        die("Failed to dup2(STDERR)");
      break;
    }
    case kPipe:
      if ((dup2(*stdouterr_pipe_.wr, STDERR_FILENO) == -1))
        die("Failed to dup2(STDERR)");
      break;
  }

  // Close stdin/out + any file descriptor that we might have mistakenly
  // not marked as FD_CLOEXEC.
  for (int i = 0; i < 128; i++) {
    if (i != STDIN_FILENO && i != STDERR_FILENO && i != STDOUT_FILENO &&
        i != parent_stderr)
      close(i);
  }

  // Clears O_CLOEXEC from stdin/out/err. These are the only FDs that we want
  // to be preserved after the exec().
  set_fd_close_on_exec(STDIN_FILENO, false);
  set_fd_close_on_exec(STDOUT_FILENO, false);
  set_fd_close_on_exec(STDERR_FILENO, false);

  // If |cmd| is a path use execv() (which takes a path), othewise use exevp()
  // which uses the shell and follows PATH.
  if (strchr(argv_[0], '/')) {
    execv(argv_[0], argv_.data());
  } else {
    execvp(argv_[0], argv_.data());
  }

  // Reached only if execv fails.
  die("execv() failed");
}

void Subprocess::BuildArgv() {
  // This sets up the char** argv buffer, deriving the pointers only after all
  // the insertions (the vector resizes would invalidate them otherwise).
  argv_buffer_.clear();
  argv_.clear();
  std::vector<size_t> argv_offsets;
  argv_offsets.push_back(0);
  argv_buffer_.insert(argv_buffer_.end(), cmd.begin(), cmd.end());
  argv_buffer_.push_back('\0');
  for (const std::string& arg : this->args) {
    argv_offsets.push_back(argv_buffer_.size());
    argv_buffer_.insert(argv_buffer_.end(), arg.begin(), arg.end());
    argv_buffer_.push_back('\0');
  }
  argv_buffer_.shrink_to_fit();

  for (size_t off : argv_offsets)
    argv_.push_back(&argv_buffer_[off]);
  argv_.push_back(nullptr);
}

std::string Subprocess::ToString() const {
  std::string str;
  for (size_t i = 0; i < args.size(); i++) {
    str += i > 0 ? " \"" : "";
    str += args[i];
    str += i > 0 ? "\"" : "";
  }
  return str;
}

}  // namespace base
}  // namespace perfetto
