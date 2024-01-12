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

#include "deflate_working_state.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "perfetto/base/status.h"

namespace perfetto::trace_redaction {

void DeflateWorkingState::Begin(const std::vector<std::string>& intern_table) {
  redirect_.clear();
  new_intern_table_.clear();
  new_intern_look_up_.clear();

  for (size_t i = 0; i < intern_table.size(); i++) {
    const auto& str = intern_table[i];

    // Try adding the string to new_intern_table_ index. If that string was
    // already added, it won't be added and the old value will be used.
    auto it = new_intern_look_up_.try_emplace(str, new_intern_table_.size());

    if (it.second) {
      new_intern_table_.push_back(str);
    }

    // Add a mapping from the old comm value to a new comm value. At this
    // point a comm value for the old intern table can be transformed into
    // a comm value into the new intern table.
    redirect_.emplace(i, it.first->second);
  }
}

base::Status DeflateWorkingState::Pack(std::vector<uint32_t>* comm) {
  for (uint32_t& comm_it : *comm) {
    auto it = redirect_.find(comm_it);

    if (it == redirect_.end()) {
      return base::ErrStatus(
          "Failed to find a comm mapping while deflating compact sched.");
    }

    comm_it = it->second;
  }

  return base::OkStatus();
}

void DeflateWorkingState::End(std::vector<std::string>* intern_table) {
  intern_table->swap(new_intern_table_);
}

}  // namespace perfetto::trace_redaction
