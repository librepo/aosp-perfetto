/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_SORTER_TOKENIZED_OBJECT_STORE_H_
#define SRC_TRACE_PROCESSOR_SORTER_TOKENIZED_OBJECT_STORE_H_

#include <limits>
#include <utility>
#include <vector>

#include "perfetto/ext/base/circular_queue.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/sorter/sorter_common.h"
#include "src/trace_processor/util/bump_allocator.h"

namespace perfetto {
namespace trace_processor {

// Helper class which stores tokenized objects while the corresponding events
// are being sorted by TraceSorter.
//
// This class intrusively compresses the tokenized objects as much as possible
// to reduce their memory footprint. This is important to reduce the peak memory
// usage of TraceProcessor which is always hit at some point during sorting.
// The tokenized objects make up the vast majority of this peak so the
// complexity in this class produces big reductions in the peak.
//
// go/perfetto-tp-memory-use gives an overview of trace processor memory usage.
class TokenizedObjectStore {
 public:
  // Creates an object store for holding tokenized objects.
  TokenizedObjectStore();

  template <typename T>
  void Append(TimestampedEvent& event,
              TimestampedEvent::Type event_type,
              T object) {
    BumpAllocator::AllocId id = Append(event, std::move(object));
    event.event_type = event_type;
    event.alloc_id = id.Serialize();
  }

  template <typename T>
  T Extract(const TimestampedEvent& event) {
    auto id = BumpAllocator::AllocId::FromSerialized(event.alloc_id);
    auto wrapper = base::OnScopeExit([this, id]() { allocator_.Free(id); });
    return Extract<T>(event, id);
  }

  uint32_t PastEndSerializedId() { return allocator_.PastEndSerializedId(); }

  void FreeMemory();

 private:
  struct InternedBlob {
    RefPtr<TraceBlob> blob;
    size_t offset;
    uint32_t refcount;
  };
  struct InternedSequenceState {
    RefPtr<PacketSequenceStateGeneration> seq_state;
    uint32_t refcount;
  };
  struct InterningChunk {
    std::vector<InternedBlob> blobs;
    std::vector<InternedSequenceState> seq_states;
    uint16_t blob_compare_index = std::numeric_limits<uint16_t>::max();
  };

  template <typename T>
  BumpAllocator::AllocId Append(TimestampedEvent&, T object) {
    static_assert(sizeof(T) % 8 == 0, "Size must be a multiple of 8");
    static_assert(alignof(T) == 8, "Alignment must be 8");
    BumpAllocator::AllocId id = allocator_.Alloc(sizeof(T));
    new (allocator_.GetPointer(id)) T(std::move(object));
    return id;
  }
  BumpAllocator::AllocId Append(TimestampedEvent&, TracePacketData);
  BumpAllocator::AllocId Append(TimestampedEvent&, TrackEventData);

  template <typename T>
  T Extract(const TimestampedEvent&, BumpAllocator::AllocId id) {
    T* typed_ptr = static_cast<T*>(allocator_.GetPointer(id));
    T object(std::move(*typed_ptr));
    typed_ptr->~T();
    return object;
  }
  template <>
  TracePacketData Extract<TracePacketData>(const TimestampedEvent&,
                                           BumpAllocator::AllocId);
  template <>
  TrackEventData Extract<TrackEventData>(const TimestampedEvent&,
                                         BumpAllocator::AllocId);

  uint32_t AppendTracePacketData(TimestampedEvent&,
                                 TracePacketData,
                                 BumpAllocator::AllocId,
                                 uint16_t&,
                                 uint16_t&);
  TracePacketData ExtractTracePacketData(const TimestampedEvent&,
                                         BumpAllocator::AllocId,
                                         uint16_t,
                                         uint16_t,
                                         uint32_t);

  InterningChunk& GetInterningChunk(BumpAllocator::AllocId);
  std::pair<uint16_t, uint32_t> InternTraceBlob(BumpAllocator::AllocId,
                                                const TraceBlobView&);
  uint16_t InternSeqState(BumpAllocator::AllocId,
                          RefPtr<PacketSequenceStateGeneration>);

  // The allocator from which allocations for tokenized objects are serviced.
  BumpAllocator allocator_;
  base::CircularQueue<InterningChunk> interning_chunks_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SORTER_TOKENIZED_OBJECT_STORE_H_
