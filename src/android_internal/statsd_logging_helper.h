/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef SRC_ANDROID_INTERNAL_STATSD_LOGGING_HELPER_H_
#define SRC_ANDROID_INTERNAL_STATSD_LOGGING_HELPER_H_

#include <string>
#include <vector>

#include "perfetto/base/compiler.h"
#include "src/android_internal/lazy_library_loader.h"
#include "src/android_internal/perfetto_atoms.h"
#include "src/android_internal/statsd_logging.h"

namespace perfetto {
namespace android_internal {

inline void LogUploadEventIfAndroid(PerfettoStatsdAtom atom,
                                    int64_t uuid_lsb,
                                    int64_t uuid_msb) {
#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)
  PERFETTO_LAZY_LOAD(android_internal::StatsdLogUploadEvent, log_event_fn);
  log_event_fn(atom, uuid_lsb, uuid_msb);
#else
  base::ignore_result(atom);
  base::ignore_result(uuid_lsb);
  base::ignore_result(uuid_msb);
#endif
}

inline void LogTriggerEventsIfAndroid(
    PerfettoTriggerAtom atom,
    const std::vector<std::string>& triggers) {
#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)
  PERFETTO_LAZY_LOAD(android_internal::StatsdLogTriggerEvent, log_event_fn);
  for (const std::string& trigger_name : triggers) {
    log_event_fn(atom, trigger_name.c_str());
  }
#else
  base::ignore_result(atom);
  base::ignore_result(triggers);
#endif
}

}  // namespace android_internal
}  // namespace perfetto

#endif  // SRC_ANDROID_INTERNAL_STATSD_LOGGING_HELPER_H_
