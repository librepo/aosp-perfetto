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

#include "src/trace_redaction/remap_to_synth_threads.h"

namespace perfetto::trace_redaction {

base::Status RemapToSynthThreads::Modify(const Context& context,
                                         uint64_t ts,
                                         int32_t cpu,
                                         int32_t* pid,
                                         std::string*) const {
  PERFETTO_DCHECK(pid);
  PERFETTO_DCHECK(context.package_uid.has_value());
  PERFETTO_DCHECK(context.synthetic_threads);
  PERFETTO_DCHECK(!context.synthetic_threads->tids.empty());
  PERFETTO_DCHECK(static_cast<size_t>(cpu) <
                  context.synthetic_threads->tids.size());

  auto cpu_index = static_cast<size_t>(cpu);

  if (!context.timeline->PidConnectsToUid(ts, *pid, *context.package_uid)) {
    *pid = context.synthetic_threads->tids.at(cpu_index);
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
