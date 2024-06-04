/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TRACING_SERVICE_UTILS_H_
#define SRC_TRACING_SERVICE_UTILS_H_

#include "perfetto/ext/base/uuid.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "src/android_stats/perfetto_atoms.h"

// This is a macro because we want the call-site line number for the ELOG.
#define PERFETTO_SVC_ERR(...) \
  (PERFETTO_ELOG(__VA_ARGS__), ::perfetto::base::ErrStatus(__VA_ARGS__))

namespace perfetto {

void MaybeLogUploadEvent(const TraceConfig& cfg,
                         const base::Uuid& uuid,
                         PerfettoStatsdAtom atom,
                         const std::string& trigger_name = "");

void MaybeLogTriggerEvent(const TraceConfig& cfg,
                          PerfettoTriggerAtom atom,
                          const std::string& trigger_name);
}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_UTILS_H_
