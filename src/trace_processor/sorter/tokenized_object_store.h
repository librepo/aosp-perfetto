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

#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "perfetto/ext/base/circular_queue.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/parser_types.h"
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
  // Identifier returned when appending items to this store. This id can
  // later by passed to |Extract| to retrieve the event..
  struct Id {
    // The number of bits available for store data "out-of-band" (i.e. by
    // bitpacking in free bits available in another data structure.)
    static constexpr uint32_t kOutOfBandBits = 28;
    static constexpr uint32_t kMaxOutOfBandValue = (1u << kOutOfBandBits) - 1;

    // The allocator id of the object in the store.
    BumpAllocator::AllocId alloc_id;

    // "Out-of-band" data for this object. This squeezing as much memory as
    // possible out of other data structures by using free bits there to store
    // parts of the objects added to this store.
    uint32_t out_of_band : kOutOfBandBits;
  };
  static_assert(protozero::proto_utils::kMaxMessageLength <=
                    Id::kMaxOutOfBandValue,
                "Packet length must fit in out-of-band field");

  // Appends an object of type |T| to the object store. Returns an id for
  // looking up the object later using |Extract|.
  template <typename T>
  Id Append(T object) {
    static_assert(sizeof(T) % 8 == 0, "Size must be a multiple of 8");
    static_assert(alignof(T) == 8, "Alignment must be 8");
    BumpAllocator::AllocId id = allocator_.Alloc(sizeof(T));
    new (allocator_.GetPointer(id)) T(std::move(object));
    return Id{id, 0};
  }
  Id Append(TracePacketData data) {
    return Append(TrackEventData(std::move(data)));
  }
  Id Append(TrackEventData);

  // Extracts an object of type |T| from the object store using an id previously
  // returned by |Append|. This type *must* match the type added using Append.
  // Mismatching types will caused undefined behaviour.
  template <typename T>
  T Extract(Id id) {
    T* typed_ptr = static_cast<T*>(allocator_.GetPointer(id.alloc_id));
    T object(std::move(*typed_ptr));
    typed_ptr->~T();
    allocator_.Free(id.alloc_id);
    return object;
  }
  template <>
  TracePacketData Extract<TracePacketData>(Id id) {
    return Extract<TrackEventData>(id).trace_packet_data;
  }
  template <>
  TrackEventData Extract<TrackEventData>(Id);

  // Returns the serialized "past-the-end" id from the underlying allocator.
  uint32_t PastEndSerializedAllocId() {
    return allocator_.PastEndSerializedId();
  }

  // Attempts to free any memory retained by this store and the underlying
  // allocator.
  void FreeMemory();

 private:
  struct BlobWithOffset {
    TraceBlob* blob;
    size_t offset;
  };
  struct InterningChunk {
    std::vector<BlobWithOffset> blobs;
    std::vector<PacketSequenceStateGeneration*> seq_states;
  };

  uint32_t InternTraceBlob(InterningChunk&, const TraceBlobView&);
  uint16_t InternSeqState(InterningChunk&,
                          RefPtr<PacketSequenceStateGeneration>);

  InterningChunk& GetInterningChunk(BumpAllocator::AllocId);
  uint32_t AddTraceBlob(InterningChunk&, const TraceBlobView&);

  BumpAllocator allocator_;
  base::CircularQueue<InterningChunk> interning_chunks_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SORTER_TOKENIZED_OBJECT_STORE_H_
