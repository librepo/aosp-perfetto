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

#include "inflate_working_state.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "perfetto/base/status.h"

namespace perfetto::trace_redaction {

void InflateWorkingState::Begin(const std::vector<std::string>& intern_table) {
  pid_to_new_comm_.clear();
  new_intern_table_.clear();

  old_intern_table_.clear();
  old_intern_table_.insert(old_intern_table_.end(), intern_table.begin(),
                           intern_table.end());
}

/**
 * Consume a comm table, updating it to point to new intern table entries that
 * will be exported when `End()` is called.
 */
void InflateWorkingState::Remap(std::vector<uint32_t>* comm) {
  for (uint32_t& intern_index : *comm) {
    std::string_view intern_string = old_intern_table_.at(intern_index);
    new_intern_table_.emplace_back(intern_string);
    intern_index = static_cast<uint32_t>(new_intern_table_.size() - 1);
  }
}

/**
 * Replace a intern table with the working state's intern table. This will
 * invalidate the working state's intern table. `Reset()` must be called after
 * calling `StampInternTable()`.
 */
void InflateWorkingState::End(std::vector<std::string>* intern_table) {
  intern_table->swap(new_intern_table_);
}

}  // namespace perfetto::trace_redaction
