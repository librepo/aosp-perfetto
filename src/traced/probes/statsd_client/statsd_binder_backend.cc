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

bool StatsdAddDataSubscriber(int in, int out, int timeoutSeconds) {
  PERFETTO_LAZY_LOAD(android_internal::StatsdAddDataSubscriber, fn);
  if (fn) {
    return fn(in, out, timeoutSeconds);
  }
  return false;
}

}  // namespace

BinderStatsdBackend::BinderStatsdBackend(std::string input_,
                                         base::ScopedFile output_wr)
    : StatsdBackend(std::move(input_), std::move(output_wr)) {
  base::Pipe pipe = base::Pipe::Create();
  PERFETTO_CHECK(pipe.rd);
  base::ScopedFile output = TakeOutput();
  int in_num = pipe.rd.get();
  int out_num = output.get();
  StatsdAddDataSubscriber(in_num, out_num, /*timeout seconds*/ -1);
  base::WriteAll(pipe.wr.get(), input().c_str(), input().size());
}

// virtual
BinderStatsdBackend::~BinderStatsdBackend() = default;

}  // namespace perfetto
