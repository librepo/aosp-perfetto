/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/sorter/tokenized_object_store.h"

#include <stdint.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <type_traits>
#include <utility>

#include "perfetto/base/compiler.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/util/bump_allocator.h"

namespace perfetto {
namespace trace_processor {
namespace {

struct alignas(8) TrackEventDataDescriptor {
  static constexpr uint8_t kMaxOffsetFromInternedBlobBits = 25;
  static constexpr uint32_t kMaxOffsetFromInternedBlob =
      (1Ul << kMaxOffsetFromInternedBlobBits) - 1;

  static constexpr uint8_t kMaxExtraCountersBits = 4;
  static constexpr uint8_t kMaxExtraCounters = (1 << kMaxExtraCountersBits) - 1;
  static_assert(TrackEventData::kMaxNumExtraCounters <= kMaxExtraCounters,
                "Counter bits must be able to fit TrackEventData counters");

  uint16_t intern_blob_index;
  uint16_t intern_seq_index;
  uint32_t intern_blob_offset : kMaxOffsetFromInternedBlobBits;
  bool has_thread_timestamp : 1;
  bool has_thread_instruction_count : 1;
  bool has_counter_value : 1;
  uint8_t extra_counter_count : kMaxExtraCountersBits;
};
static_assert(sizeof(TrackEventDataDescriptor) == 8,
              "CompressedTracePacketData must be small");
static_assert(alignof(TrackEventDataDescriptor) == 8,
              "CompressedTracePacketData must be 8-aligned");

template <typename T>
T ReadFromPtr(uint8_t** ptr) {
  T* typed_ptr = reinterpret_cast<T*>(*ptr);
  T value(std::move(*typed_ptr));
  typed_ptr->~T();
  *ptr += sizeof(T);
  return value;
}

template <typename T>
uint8_t* WriteToPtr(uint8_t* ptr, T value) {
  new (ptr) T(std::move(value));
  return ptr + sizeof(T);
}

uint32_t GetAllocSize(const TrackEventDataDescriptor& desc) {
  uint32_t alloc_size = sizeof(TrackEventDataDescriptor);
  alloc_size += desc.has_thread_instruction_count * sizeof(int64_t);
  alloc_size += desc.has_thread_timestamp * sizeof(int64_t);
  alloc_size += desc.has_counter_value * sizeof(double);
  alloc_size += desc.extra_counter_count * sizeof(double);
  return alloc_size;
}

}  // namespace

TokenizedObjectStore::Id TokenizedObjectStore::Append(TrackEventData ted) {
  TrackEventDataDescriptor desc;
  desc.has_thread_instruction_count = ted.thread_instruction_count.has_value();
  desc.has_thread_timestamp = ted.thread_timestamp.has_value();
  desc.has_counter_value = std::not_equal_to<double>()(ted.counter_value, 0);
  desc.extra_counter_count = ted.CountExtraCounterValues();

  BumpAllocator::AllocId alloc_id = allocator_.Alloc(GetAllocSize(desc));
  InterningChunk& chunk = GetInterningChunk(alloc_id);

  const TracePacketData& tpd = ted.trace_packet_data;
  desc.intern_blob_offset = InternTraceBlob(chunk, tpd.packet);
  desc.intern_blob_index = static_cast<uint16_t>(chunk.blobs.size() - 1);
  desc.intern_seq_index = InternSeqState(chunk, std::move(tpd.sequence_state));

  uint8_t* ptr = static_cast<uint8_t*>(allocator_.GetPointer(alloc_id));
  ptr = WriteToPtr(ptr, desc);
  if (desc.has_thread_instruction_count) {
    ptr = WriteToPtr(ptr, ted.thread_instruction_count.value());
  }
  if (desc.has_thread_timestamp) {
    ptr = WriteToPtr(ptr, ted.thread_timestamp.value());
  }
  if (desc.has_counter_value) {
    ptr = WriteToPtr(ptr, ted.counter_value);
  }
  for (uint32_t i = 0; i < desc.extra_counter_count; ++i) {
    ptr = WriteToPtr(ptr, ted.extra_counter_values[i]);
  }
  uint32_t packet_size = static_cast<uint32_t>(tpd.packet.size());
  PERFETTO_CHECK(packet_size <= protozero::proto_utils::kMaxMessageLength);
  return Id{alloc_id, packet_size};
}

template <>
TrackEventData TokenizedObjectStore::Extract<TrackEventData>(Id id) {
  uint8_t* ptr = static_cast<uint8_t*>(allocator_.GetPointer(id.alloc_id));
  TrackEventDataDescriptor desc = ReadFromPtr<TrackEventDataDescriptor>(&ptr);
  InterningChunk& chunk = GetInterningChunk(id.alloc_id);

  BlobWithOffset& bwo = chunk.blobs[desc.intern_blob_index];
  TraceBlobView tbv(RefPtr<TraceBlob>::FromReleasedUnsafe(bwo.blob),
                    bwo.offset + desc.intern_blob_offset, id.out_of_band);
  auto seq = RefPtr<PacketSequenceStateGeneration>::FromReleasedUnsafe(
      chunk.seq_states[desc.intern_seq_index]);

  TrackEventData ted{std::move(tbv), std::move(seq)};
  if (desc.has_thread_instruction_count) {
    ted.thread_instruction_count = ReadFromPtr<int64_t>(&ptr);
  }
  if (desc.has_thread_timestamp) {
    ted.thread_timestamp = ReadFromPtr<int64_t>(&ptr);
  }
  if (desc.has_counter_value) {
    ted.counter_value = ReadFromPtr<double>(&ptr);
  }
  for (uint32_t i = 0; i < desc.extra_counter_count; ++i) {
    ted.extra_counter_values[i] = ReadFromPtr<double>(&ptr);
  }
  allocator_.Free(id.alloc_id);
  return ted;
}

uint32_t TokenizedObjectStore::InternTraceBlob(InterningChunk& chunk,
                                               const TraceBlobView& tbv) {
  if (chunk.blobs.empty()) {
    return AddTraceBlob(chunk, tbv);
  }

  BlobWithOffset& interned = chunk.blobs.back();
  if (interned.blob != tbv.blob().get()) {
    return AddTraceBlob(chunk, tbv);
  }
  PERFETTO_CHECK(interned.offset <= tbv.offset());

  // To allow our offsets in the store to be 16 bits, we intern not only the
  // TraceBlob pointer but also the offset. By having this double indirection,
  // we can store offset always as uint16 at the cost of having storing
  // blobs here more often: this more than pays for itself as in the
  // majority of cases the offsets are small anyway.
  size_t rel_offset = tbv.offset() - interned.offset;
  if (rel_offset > TrackEventDataDescriptor::kMaxOffsetFromInternedBlob) {
    return AddTraceBlob(chunk, tbv);
  }

  // Intentionally "leak" this pointer. This essentially keeps the refcount
  // of this TraceBlob one higher than the number of RefPtrs pointing to it.
  // This allows avoid storing the same RefPtr n times.
  //
  // Calls to this function are paired to Extract<TrackEventData> which picks
  // up this "leaked" pointer.
  TraceBlob* leaked = tbv.blob().ReleaseUnsafe();
  base::ignore_result(leaked);
  return static_cast<uint32_t>(rel_offset);
}

uint16_t TokenizedObjectStore::InternSeqState(
    InterningChunk& chunk,
    RefPtr<PacketSequenceStateGeneration> ptr) {
  // Look back at most 32 elements. This should be far enough in most cases
  // unless either: a) we are essentially round-robining between >32 sequences
  // b) we are churning through generations. Either case seems patahlogical.
  size_t lookback = std::min<size_t>(32u, chunk.seq_states.size());
  for (uint32_t i = 0; i < lookback; ++i) {
    uint16_t idx = static_cast<uint16_t>(chunk.seq_states.size() - 1 - i);
    if (chunk.seq_states[idx] == ptr.get()) {
      // Intentionally "leak" this pointer. See above where we do this for
      // TraceBlob for an explanation.
      PacketSequenceStateGeneration* leaked = ptr.ReleaseUnsafe();
      base::ignore_result(leaked);
      return idx;
    }
  }
  chunk.seq_states.emplace_back(ptr.ReleaseUnsafe());
  PERFETTO_CHECK(chunk.seq_states.size() <=
                 std::numeric_limits<uint16_t>::max());
  return static_cast<uint16_t>(chunk.seq_states.size() - 1);
}

TokenizedObjectStore::InterningChunk& TokenizedObjectStore::GetInterningChunk(
    BumpAllocator::AllocId id) {
  PERFETTO_CHECK(allocator_.erased_front_chunks_count() <= id.chunk_index);
  uint32_t intern_idx = id.chunk_index - allocator_.erased_front_chunks_count();
  uint32_t intern_size = static_cast<uint32_t>(interning_chunks_.size());
  for (uint32_t i = intern_size; i < intern_idx + 1; ++i) {
    interning_chunks_.emplace_back();
  }
  return interning_chunks_.at(intern_idx);
}

uint32_t TokenizedObjectStore::AddTraceBlob(InterningChunk& chunk,
                                            const TraceBlobView& tbv) {
  chunk.blobs.emplace_back(
      BlobWithOffset{tbv.blob().ReleaseUnsafe(), tbv.offset()});
  PERFETTO_CHECK(chunk.blobs.size() <= std::numeric_limits<uint16_t>::max());
  return 0u;
}

void TokenizedObjectStore::FreeMemory() {
  interning_chunks_.erase_front(allocator_.EraseFrontFreeChunks());
}

}  // namespace trace_processor
}  // namespace perfetto
