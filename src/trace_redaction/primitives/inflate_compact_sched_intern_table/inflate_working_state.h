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

#ifndef SRC_TRACE_REDACTION_PRIMITIVES_INFLATE_COMPACT_SCHED_INTERN_TABLE_INFLATE_WORKING_STATE_H_
#define SRC_TRACE_REDACTION_PRIMITIVES_INFLATE_COMPACT_SCHED_INTERN_TABLE_INFLATE_WORKING_STATE_H_

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "perfetto/base/status.h"

namespace perfetto::trace_redaction {

class InflateWorkingState {
 public:
  void Begin(const std::vector<std::string>& intern_table);

  void Remap(std::vector<uint32_t>* comm);

  /**
   * Replace a intern table with the working state's intern table. This will
   * invalidate the working state's intern table. `Reset()` must be called after
   * calling `StampInternTable()`.
   */
  void End(std::vector<std::string>* intern_table);

 private:
  std::unordered_map<int32_t, uint32_t> pid_to_new_comm_;
  std::vector<std::string> new_intern_table_;
  std::vector<std::string> old_intern_table_;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_PRIMITIVES_INFLATE_COMPACT_SCHED_INTERN_TABLE_INFLATE_WORKING_STATE_H_
