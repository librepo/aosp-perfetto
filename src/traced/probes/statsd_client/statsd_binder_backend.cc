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

#include "statsd_binder_backend.h"

#include <unistd.h>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/utils.h"
#include "src/android_internal/lazy_library_loader.h"
#include "src/android_internal/statsd_cmd.h"

namespace perfetto {
namespace {

bool RunStatsdShellCmd(int in,
                       int out,
                       int err,
                       const char** argv,
                       uint32_t argc) {
  PERFETTO_LAZY_LOAD(android_internal::RunStatsdShellCmd, fn);
  if (fn) {
    return fn(in, out, err, argv, argc);
  }
  return false;
}

}  // namespace

BinderStatsdBackend::BinderStatsdBackend(std::string input,
                                         base::ScopedFile output_wr)
    : StatsdBackend(std::move(input), std::move(output_wr)) {
  const char* argv[] = {
      "stats",
      "data-subscribe",
  };
  uint32_t argc = static_cast<uint32_t>(base::ArraySize(argv));
  PERFETTO_CHECK(pipe_.rd);
  base::ScopedFile output = TakeOutputFd();
  int in_num = pipe_.rd.get();
  int out_num = output.get();
  int err_num = STDERR_FILENO;
  RunStatsdShellCmd(in_num, out_num, err_num, argv, argc);
  base::WriteAll(pipe_.wr.get(), input().c_str(), input().size());
}

// virtual
BinderStatsdBackend::~BinderStatsdBackend() = default;

}  // namespace perfetto
