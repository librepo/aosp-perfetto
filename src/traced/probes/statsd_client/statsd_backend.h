/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACED_PROBES_STATSD_CLIENT_STATSD_BACKEND_H_
#define SRC_TRACED_PROBES_STATSD_CLIENT_STATSD_BACKEND_H_

#include "perfetto/ext/base/scoped_file.h"

namespace perfetto {

// We have two ways to talk to statsd:
// - via execing cmd
// - via binder:
// https://cs.android.com/android/platform/superproject/+/master:frameworks/native/libs/binder/ndk/include_cpp/android/binder_interface_utils.h;l=239?q=android%2Fbinder_interface_utils.h
// TODO(hjd): Implement binder backend.
class StatsdBackend {
 public:
  // output is a file descriptor that StatsdBackend will continously
  // write to until the backend is destroyed. Normally this would be the
  // 'write' side of a pipe.
  StatsdBackend(std::string input, base::ScopedFile output_wr);
  virtual ~StatsdBackend();

  std::string input() const { return input_; }

  base::ScopedFile TakeOutput() { return std::move(output_wr_); }

 private:
  // Encoded ShellConfig which will be written to statsd stdin.
  std::string input_;
  // stdout file descriptor. Normally one end of a pipe.
  base::ScopedFile output_wr_;
};

}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_STATSD_CLIENT_STATSD_BACKEND_H_
