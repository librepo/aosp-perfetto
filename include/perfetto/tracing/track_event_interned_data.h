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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_INTERNED_DATA_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_INTERNED_DATA_H_

#include "perfetto/tracing/internal/track_event_internal.h"

#include <map>

namespace perfetto {

// |ValueType| must be hashable.
// TODO(skyostil): Add size hints.
// TODO(skyostil): Make hashing optionanal.
template <typename InternedDataType, size_t FieldNumber, typename ValueType>
class TrackEventInternedData : public internal::BaseTrackEventInternedData {
 public:
  static size_t Get(TrackEventContext* ctx, ValueType value) {
    // First check if the value exists in the index.
    auto instance = ctx->GetInternedData<InternedDataType>(FieldNumber);
    size_t hash = InternedDataType::Hash(value);
    auto it = instance->data_.find(hash);
    if (it != instance->data_.end())
      return it->second;

    // If not, we need to add a new entry and emit the definition of the
    // interned value into the trace.
    size_t iid = instance->data_.size() + 1;
    it = instance->data_.insert(std::make_pair(hash, iid)).first;
    ctx->AddInternedData(
        [value, iid](protos::pbzero::InternedData* interned_data) {
          InternedDataType::Commit(interned_data, iid, value);
        });
    return iid;
  }

 private:
  static size_t Hash(const ValueType& value) {
    return std::hash<ValueType>()(value);
  }

  // Map of data hashes to interning ids.
  std::map<size_t, size_t> data_;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_INTERNED_DATA_H_
