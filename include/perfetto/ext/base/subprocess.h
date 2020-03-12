/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_SUBPROCESS_H_
#define INCLUDE_PERFETTO_EXT_BASE_SUBPROCESS_H_

#include <functional>
#include <initializer_list>
#include <string>
#include <thread>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/proc_utils.h"
#include "perfetto/ext/base/pipe.h"
#include "perfetto/ext/base/scoped_file.h"

namespace perfetto {
namespace base {

class Subprocess {
 public:
  enum Status {
    kNotStarted = 0,
    kRunning,
    kTimedOut,
    kExited,
    kSignalled,
  };

  enum OutputMode {
    kInherit = 0,  // Inherit's the caller process stdout/stderr.
    kDevNull,      // dup() onto /dev/null
    kPipe          // dup() onto a pipe, so it can be read back.
  };

  struct Args {
    Args(std::initializer_list<std::string> _cmd = {}) : cmd(_cmd) {}
    std::vector<std::string> cmd;
    std::string argv0_override;
    std::function<void()> entrypoint;
    std::vector<std::string> env;
    std::vector<int> preserve_fds;
    std::string input;
    OutputMode stdout_mode = kInherit;
    OutputMode stderr_mode = kInherit;

    std::string ToString() const;
  };

  explicit Subprocess(std::initializer_list<std::string> cmd = {});
  Subprocess(Subprocess&&) noexcept;
  Subprocess& operator=(Subprocess&&);
  ~Subprocess();

  // Starts the subprocess but doesn't wait for its termination. The caller
  // Must call Wait() or see a succesfull Poll() before destroying the object.
  void Start();

  // Wait for process termination.
  Status Wait(int timeout_ms = 0);

  // Equivalent of Start() + Wait();
  // Returns true if the process exited cleanly with return code 0. False in
  // any othe case.
  bool Call(int timeout_ms = 0);

  Status Poll();

  // Sends a SIGKILL and wait to see the process termination.
  void KillAndWaitForTermination();

  PlatformProcessId pid() const { return pid_; }
  Status status() const { return status_; }
  int returncode() const { return returncode_; }

  // This contains both stdout and stderr (if the corresponding _mode == kPipe).
  // It's non-const so the caller can std::move() it.
  std::string& output() {
    PERFETTO_CHECK(args.stdout_mode == kPipe || args.stderr_mode == kPipe);
    return output_;
  }

  Args args;

 private:
  Subprocess(const Subprocess&) = delete;
  Subprocess& operator=(const Subprocess&) = delete;
  void TryPushStdin();
  void TryReadStdoutAndErr();
  void TryReadExitStatus();
  void KillAtMostOnce();
  bool PollInternal(int poll_timeout_ms);

  base::Pipe stdin_pipe_;
  base::Pipe stdouterr_pipe_;
  base::Pipe exit_status_pipe_;
  PlatformProcessId pid_;
  size_t input_written_ = 0;
  bool killed_ = false;
  bool timed_out_ = false;
  Status status_ = kNotStarted;
  int returncode_ = -1;
  std::string output_;  // Stdin+stderr. Only when kPipe.
  std::thread waitpid_thread_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_SUBPROCESS_H_
