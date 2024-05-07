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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_INCREMENTAL_STATE_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_INCREMENTAL_STATE_H_

#include <memory>
#include <optional>
#include <unordered_map>
#include "perfetto/trace_processor/ref_counted.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/proto/track_event_sequence_state.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/util/interned_message_view.h"

namespace perfetto::trace_processor {

class TraceProcessorContext;

class StackProfileSequenceState;
class ProfilePacketSequenceState;
class V8SequenceState;

using CustomStateClasses = std::tuple<StackProfileSequenceState,
                                      ProfilePacketSequenceState,
                                      V8SequenceState>;

class IncrementalState : public RefCounted {
 public:
  static RefPtr<IncrementalState> CreateFirst(TraceProcessorContext* context) {
    auto res = RefPtr<IncrementalState>(new IncrementalState(context));
    // State is invalid until next incremental state cleared signal.
    res->set_invalid();
    return res;
  }

  RefPtr<IncrementalState> OnPacketLoss();
  RefPtr<IncrementalState> OnIncrementalStateCleared();

  TraceProcessorContext* context() const { return context_; }

  bool is_valid() const { return is_valid_; }

  // Extension point for custom incremental state. This method allows you to
  // attach custom state to the current `IncrementalState`. There is a 1:1
  // relation between a `IncrementalState` instance and a custom state instance.
  // Custom state instances have access to the `IncrementalState` associated
  // with them as it is passed as a single `const IncrementalState*` parameter
  // to their constructor. Custom state classes also need to inherit from
  // `Destructible`.
  //
  // A common use case for this custom state is to store cache mappings between
  // interning ids (iid) and TraceProcessor objects (e.g. table row). When we
  // see an iid we need to access the InternedMessageView for that iid, and
  // possibly do some computations, the result of all of this could then be
  // cached so that next time we encounter the same iid we could reuse this
  // cached value. This caching is only valid until incremental state is
  // cleared, from then on subsequent iid values on the sequence will no longer
  // refer to the same entities as the iid values before the clear. Custom state
  // classes no not need to explicitly handle this: they are attached to an
  // `IncrementalState` instance, and a new one is created when the state is
  // cleared, so iid values after the clear will be processed by a new (empty)
  // custom state instance.
  template <typename T>
  std::remove_cv_t<T>* GetCustomState() const;

  TrackEventSequenceState* track_event_sequence_state() {
    return &track_event_sequence_state_;
  }

  bool pid_and_tid_valid() const {
    return track_event_sequence_state_.pid_and_tid_valid();
  }
  int32_t pid() const { return track_event_sequence_state_.pid(); }
  int32_t tid() const { return track_event_sequence_state_.tid(); }

  // Returns |nullptr| if the message with the given |iid| was not found (also
  // records a stat in this case).
  template <uint32_t FieldId, typename MessageType>
  typename MessageType::Decoder* LookupInternedMessage(uint64_t iid) const {
    auto* interned_message_view = GetInternedMessageView(FieldId, iid);
    if (!interned_message_view)
      return nullptr;

    return interned_message_view->template GetOrCreateDecoder<MessageType>();
  }

  InternedMessageView* GetInternedMessageView(uint32_t field_id,
                                              uint64_t iid) const;

  void InternMessage(uint32_t field_id, TraceBlobView message);

 private:
  using InternedMessageMap =
      std::unordered_map<uint64_t /*iid*/, InternedMessageView>;
  using InternedFieldMap =
      std::unordered_map<uint32_t /*field_id*/, InternedMessageMap>;

  explicit IncrementalState(TraceProcessorContext* context)
      : context_(context),
        track_event_sequence_state_(TrackEventSequenceState::CreateFirst()) {}

  void set_invalid() { is_valid_ = false; }

  // Helper to find the index in a tuple of a given type. Lookups are done
  // ignoring cv qualifiers. If no index is found size of the tuple is returned.
  //
  // ATTENTION: Duplicate types in the tuple will trigger a compiler error.
  template <typename Tuple, typename Type, size_t index = 0>
  static constexpr size_t FindUniqueType() {
    constexpr size_t kSize = std::tuple_size_v<Tuple>;
    if constexpr (index < kSize) {
      using TypeAtIndex = typename std::tuple_element<index, Tuple>::type;
      if constexpr (std::is_same_v<std::remove_cv_t<Type>,
                                   std::remove_cv_t<TypeAtIndex>>) {
        static_assert(FindUniqueType<Tuple, Type, index + 1>() == kSize,
                      "Duplicate types.");
        return index;
      } else {
        return FindUniqueType<Tuple, Type, index + 1>();
      }
    } else {
      return kSize;
    }
  }

  TraceProcessorContext* const context_;
  mutable InternedFieldMap interned_data_;
  TrackEventSequenceState track_event_sequence_state_;
  mutable std::array<std::unique_ptr<Destructible>,
                     std::tuple_size_v<CustomStateClasses>>
      custom_state_;
  // TODO(carlscab): Should not be needed as clients of this class should not
  // care about validity.
  bool is_valid_ = true;
};

template <typename T>
std::remove_cv_t<T>* IncrementalState::GetCustomState() const {
  constexpr size_t index = FindUniqueType<CustomStateClasses, T>();
  static_assert(index < std::tuple_size_v<CustomStateClasses>, "Not found");
  auto& ptr = custom_state_[index];
  if (PERFETTO_UNLIKELY(ptr.get() == nullptr)) {
    ptr.reset(new T(this));
  }

  return static_cast<std::remove_cv_t<T>*>(ptr.get());
}

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_INCREMENTAL_STATE_H_
