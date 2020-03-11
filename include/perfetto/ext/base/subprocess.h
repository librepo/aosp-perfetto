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

#include <initializer_list>
#include <string>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/pipe.h"
#include "perfetto/ext/base/scoped_file.h"

namespace perfetto {
namespace base {

class Subprocess {
 public:
  Subprocess(const std::string& cmd_ = "",
             std::initializer_list<std::string> args_ = {})
      : cmd(cmd_), args(args_) {}

  enum Status {
    kInvalid = 0,
    kRunning,
    kTimedOut,
    kExited,
    kSignalled,
  };

  enum OutputMode {
    kInherit = 0,  // Inherit's the caller processs stdout/stderr.
    kDevNull,      // dup() onto /dev/null
    kPipe          // dup() onto a pipe, so it can be read back.
  };

  // Input arguments that can be set before calling Start().
  std::string cmd;
  std::vector<std::string> args;
  int timeout_ms = 0;
  std::string input;
  OutputMode stdout_mode = kInherit;
  OutputMode stderr_mode = kInherit;

  // Returns true if the process exited with code 0. False in any other case
  // (failure, timeout, crash).
  bool Call();

  Status status = kInvalid;
  int returncode = -1;

  // This contains both stdout and stderr (if the corresponding _mode == kPipe).
  const std::string& output() const {
    PERFETTO_CHECK(stdout_mode == kPipe || stderr_mode == kPipe);
    return output_;
  }

  std::string ToString() const;

 private:
  Subprocess(const Subprocess&) = delete;
  Subprocess& operator=(const Subprocess&) = delete;
  void BuildArgv();
  void TryPushStdin();
  void TryReadStdoutAndErr();
  void TryReadExitStatus();
  void ChildProcess() const __attribute__((noreturn));

  std::vector<char> argv_buffer_;
  std::vector<char*> argv_;
  base::Pipe stdin_pipe_;
  base::Pipe stdouterr_pipe_;
  base::Pipe exit_status_pipe_;
  size_t input_written_ = 0;
  bool timed_out_;
  std::string output_;  // Stdin+stderr. Only when kPipe.
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_SUBPROCESS_H_
