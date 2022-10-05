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

#include "src/traced/probes/ftrace/ftrace_print_filter.h"

#include <string.h>

#include "protos/perfetto/config/ftrace/ftrace_config.gen.h"

namespace perfetto {
namespace {
using ::perfetto::protos::gen::FtraceConfig;

}  // namespace

FtracePrintFilter::FtracePrintFilter(const FtraceConfig::PrintFilter& conf) {
  if (conf.has_allow_chars()) {
    filter_chars_ = conf.allow_chars();
    filter_allow_ = true;
  } else if (conf.has_deny_chars()) {
    filter_chars_ = conf.deny_chars();
    filter_allow_ = false;
  }
}

bool FtracePrintFilter::IsAllowed(const char* start, size_t size) const {
  if (size != 0 && filter_chars_.find(start[0]) != filter_chars_.npos) {
    return filter_allow_;
  }
  return !filter_allow_;
}

}  // namespace perfetto
