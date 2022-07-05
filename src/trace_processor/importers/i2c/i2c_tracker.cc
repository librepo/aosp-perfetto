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

#include "src/trace_processor/importers/i2c/i2c_tracker.h"

namespace perfetto {
namespace trace_processor {

void I2CTracker::Enter(int64_t ts,
                       UniqueTid utid,
                       uint32_t adapter_nr,
                       uint32_t msg_nr) {
  StringId name = i2c_adapter_to_string_id_[adapter_nr];
  if (!name.is_null()) {
    TrackId track_id = context_->track_tracker->InternThreadTrack(utid);
    std::vector<std::pair<uint32_t, uint32_t>>& ops = inflight_i2c_ops_[utid];
    if (ops.empty()) {
      context_->slice_tracker->Begin(ts, track_id, kNullStringId, name);
      ops.emplace_back(adapter_nr, msg_nr + 1);
    } else {
      ops.back().second = std::max(msg_nr + 1, ops.back().second);
    }
  }
}

void I2CTracker::Exit(int64_t ts,
                      UniqueTid utid,
                      uint32_t adapter_nr,
                      uint32_t nr_msgs) {
  StringId name = i2c_adapter_to_string_id_[adapter_nr];
  if (!name.is_null()) {
    TrackId track_id = context_->track_tracker->InternThreadTrack(utid);
    std::vector<std::pair<uint32_t, uint32_t>>& ops = inflight_i2c_ops_[utid];
    bool matched = false;
    if (!ops.empty() && ops.back().first == adapter_nr) {
      if (ops.back().second == nr_msgs) {
        matched = true;
      }
    }
    if (matched) {
      ops.pop_back();
      context_->slice_tracker->End(ts, track_id, kNullStringId, name);
    }
  }
}

I2CTracker::I2CTracker(TraceProcessorContext* context) : context_(context) {
  for (size_t i = 0; i < kMaxI2CAdapters; i++) {
    StringId id = kNullStringId;
    char str[64];
    sprintf(str, "i2c-%zu", i);
    id = context_->storage->InternString(str);
    i2c_adapter_to_string_id_[i] = id;
  }
}

I2CTracker::~I2CTracker() = default;

}  // namespace trace_processor
}  // namespace perfetto
