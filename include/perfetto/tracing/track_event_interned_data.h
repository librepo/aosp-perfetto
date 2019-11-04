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
#include <type_traits>
#include <unordered_map>

// This file has templates for defining your own interned data types to be used
// with track event. Interned data can be useful for avoiding repeating the same
// constant data (e.g., strings) throughout the trace.
//
// =============
// Example usage
// =============
//
// First define an interning index for your type. It should map to a specific
// field of interned_data.proto and define how the interned data is written into
// that message.
//
//   struct InternedLogMessageBody
//       : public perfetto::TrackEventInternedData<
//           InternedLogMessageBody,
//           perfetto::protos::pbzero::InternedData::kLogMessageBodyFieldNumber,
//           std::string> {
//     static void Commit(perfetto::protos::pbzero::InternedData* interned_data,
//                        size_t iid,
//                        const std::string& value) {
//       auto l = interned_data->add_log_message_body();
//       l->set_iid(iid);
//       l->set_body(value.data(), value.size());
//     }
//   };
//
// Next, use your interned data in a trace point as shown below. The log message
// string will only be emitted the first time the trace point is hit.
//
//   TRACE_EVENT_BEGIN(
//      "category", "Event", [&](perfetto::TrackEventContext* ctx) {
//        auto log = ctx->track_event()->set_log_message();
//        size_t body_iid = InternedLogMessageBody::Get(ctx, "Log message");
//        log->set_body_iid(body_iid);
//      });
//

namespace perfetto {

// By default, the interning index stores a full copy of the interned data. This
// ensures the same data is always mapped to the same interning id, and there is
// no danger of collisions. This comes at the cost of memory usage, however, so
// consider using HashedInternedDataTraits if that may be an issue.
//
// This type of index also performs hashing on the stored data for lookups; for
// types where this isn't necessary (e.g., raw const char*), use
// SmallInternedDataTraits.
struct BigInternedDataTraits {
  template <typename ValueType>
  using Container = std::unordered_map<ValueType, size_t>;

  template <typename ValueType>
  static bool LookUpOrInsert(Container<ValueType>* container,
                             size_t* iid,
                             const ValueType& value) {
    auto it = container->find(value);
    if (it != container->end()) {
      *iid = it->second;
      return true;
    }
    *iid = container->size() + 1;
    container->insert(std::make_pair(value, *iid));
    return false;
  }
};

// This type of interning index keeps full copies of interned data without
// hashing the values. This is a good fit for small types that can be directly
// used as index keys.
struct SmallInternedDataTraits {
  template <typename ValueType>
  using Container = std::map<ValueType, size_t>;

  template <typename ValueType>
  static bool LookUpOrInsert(Container<ValueType>* container,
                             size_t* iid,
                             const ValueType& value) {
    auto it = container->find(value);
    if (it != container->end()) {
      *iid = it->second;
      return true;
    }
    *iid = container->size() + 1;
    container->insert(std::make_pair(value, *iid));
    return false;
  }
};

// This type of interning index only stores the hash of the interned values
// instead of the values themselves. This is more efficient in terms of memory
// usage, but assumes that there are no hash collisions. If a hash collision
// occurs, two or more values will be mapped to the same interning id.
//
// Note that the given type must have a specialization for std::hash.
struct HashedInternedDataTraits {
  template <typename ValueType>
  using Container = std::map<size_t, size_t>;

  template <typename ValueType>
  static bool LookUpOrInsert(Container<ValueType>* container,
                             size_t* iid,
                             const ValueType& value) {
    auto key = std::hash<ValueType>()(value);
    auto it = container->find(key);
    if (it != container->end()) {
      *iid = it->second;
      return true;
    }
    *iid = container->size() + 1;
    container->insert(std::make_pair(key, *iid));
    return false;
  }
};

// A templated base class for an interned data type which corresponds to a field
// in interned_data.proto.
//
// |InternedDataType| must be the type of the subclass.
// |FieldNumber| is the corresponding protobuf field in InternedData.
// |ValueType| is the type which is stored in the index. It must be copyable.
// |Traits| can be used to customize the storage and lookup mechanism.
//
// The subclass should define a static method with the following signature for
// committing interned data together with the interning id |iid| into the trace:
//
//   static void Commit(perfetto::protos::pbzero::InternedData*,
//                      size_t iid,
//                      const ValueType& value);
//
template <typename InternedDataType,
          size_t FieldNumber,
          typename ValueType,
          // Avoid unnecessary hashing for pointers by default.
          typename Traits =
              typename std::conditional<(std::is_pointer<ValueType>::value),
                                        SmallInternedDataTraits,
                                        BigInternedDataTraits>::type>
class TrackEventInternedData : public internal::BaseTrackEventInternedData {
 public:
  // Return an interning id for |value|. The returned id can be immediately
  // written to the trace.
  static size_t Get(TrackEventContext* ctx, const ValueType& value) {
    // First check if the value exists in the dictionary.
    auto instance = ctx->GetInternedData<InternedDataType>(FieldNumber);
    size_t iid;
    if (PERFETTO_LIKELY(Traits::template LookUpOrInsert<ValueType>(
            &instance->index_, &iid, value))) {
      PERFETTO_DCHECK(iid);
      return iid;
    }

    // If not, we need to commit the definition of the interned value into the
    // trace. Note that even though |value| is passed by reference, the lambda
    // below captures a copy of the value which is guaranteed to be valid by the
    // time the commit happens.
    PERFETTO_DCHECK(iid);
    ctx->AddInternedData(
        [value, iid](protos::pbzero::InternedData* interned_data) {
          InternedDataType::Commit(interned_data, iid, std::move(value));
        });
    return iid;
  }

 private:
  typename Traits::template Container<ValueType> index_;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_INTERNED_DATA_H_
