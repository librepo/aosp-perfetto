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
#include <limits>
#include <utility>

#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/sorter/sorter_common.h"
#include "src/trace_processor/util/bump_allocator.h"

namespace perfetto {
namespace trace_processor {
namespace {

static constexpr uint8_t kMaxOffsetFromInternedBlobBits = 25;
static constexpr uint32_t kMaxOffsetFromInternedBlob =
    (1Ul << kMaxOffsetFromInternedBlobBits) - 1;

struct alignas(8) CompressedTracePacketData {
  uint16_t intern_blob_index;
  uint16_t intern_seq_index;
  uint8_t padding : 7;
  uint32_t intern_blob_offset : kMaxOffsetFromInternedBlobBits;
};
static_assert(sizeof(CompressedTracePacketData) == 8,
              "CompressedTracePacketData must be small");
static_assert(alignof(CompressedTracePacketData) == 8,
              "CompressedTracePacketData must be 8-aligned");

struct alignas(8) CompressedTrackEventData {
  static constexpr uint8_t kExtraCounterBits = 3;
  static constexpr uint8_t kMaxExtraCounters = 1 << kExtraCounterBits;
  static_assert(TrackEventData::kMaxNumExtraCounters <= kMaxExtraCounters,
                "Counter bits must be able to fit TrackEventData counters");

  uint16_t intern_blob_index;
  uint16_t intern_seq_index;
  uint32_t intern_blob_offset : kMaxOffsetFromInternedBlobBits;
  bool has_thread_timestamp : 1;
  bool has_thread_instruction_count : 1;
  bool has_counter_value : 1;
  uint8_t extra_counter_count : 4;
};
static_assert(sizeof(CompressedTrackEventData) == 8,
              "CompressedTracePacketData must be small");
static_assert(alignof(CompressedTrackEventData) == 8,
              "CompressedTracePacketData must be 8-aligned");

}  // namespace

TokenizedObjectStore::TokenizedObjectStore() = default;

BumpAllocator::AllocId TokenizedObjectStore::Append(TimestampedEvent& event,
                                                    TracePacketData data) {
  BumpAllocator::AllocId id =
      allocator_.Alloc(sizeof(CompressedTracePacketData));
  auto* ptr = new (allocator_.GetPointer(id)) CompressedTracePacketData();
  ptr->intern_blob_offset =
      AppendTracePacketData(event, std::move(data), id, ptr->intern_blob_index,
                            ptr->intern_seq_index);
  return id;
}

template <>
TracePacketData TokenizedObjectStore::Extract<TracePacketData>(
    const TimestampedEvent& event,
    BumpAllocator::AllocId id) {
  auto* ptr =
      static_cast<CompressedTracePacketData*>(allocator_.GetPointer(id));
  return ExtractTracePacketData(event, id, ptr->intern_blob_index,
                                ptr->intern_seq_index, ptr->intern_blob_offset);
}

BumpAllocator::AllocId TokenizedObjectStore::Append(TimestampedEvent& event,
                                                    TrackEventData data) {
  uint32_t trailing_8_byte_objects = 0;
  trailing_8_byte_objects += data.thread_instruction_count.has_value();
  trailing_8_byte_objects += data.thread_timestamp.has_value();
  trailing_8_byte_objects += data.counter_value > 0 || data.counter_value < 0;
  trailing_8_byte_objects += data.CountExtraCounterValues();

  BumpAllocator::AllocId id = allocator_.Alloc(
      sizeof(CompressedTrackEventData) + trailing_8_byte_objects * 8u);

  auto* cmp = new (allocator_.GetPointer(id)) CompressedTrackEventData();
  cmp->intern_blob_offset =
      AppendTracePacketData(event, std::move(data.trace_packet_data), id,
                            cmp->intern_blob_index, cmp->intern_seq_index);

  uint8_t* ptr =
      reinterpret_cast<uint8_t*>(cmp) + sizeof(CompressedTracePacketData);
  cmp->has_thread_instruction_count = data.thread_instruction_count.has_value();
  if (cmp->has_thread_instruction_count) {
    *reinterpret_cast<int64_t*>(ptr) = data.thread_instruction_count.value();
    ptr += sizeof(int64_t);
  }
  cmp->has_thread_timestamp = data.thread_timestamp.has_value();
  if (cmp->has_thread_timestamp) {
    *reinterpret_cast<int64_t*>(ptr) = data.thread_timestamp.value();
    ptr += sizeof(int64_t);
  }
  cmp->has_counter_value = data.counter_value > 0 || data.counter_value < 0;
  if (cmp->has_counter_value) {
    *reinterpret_cast<double*>(ptr) = data.counter_value;
    ptr += sizeof(double);
  }
  cmp->extra_counter_count = data.CountExtraCounterValues();
  for (uint32_t i = 0; i < cmp->extra_counter_count; ++i) {
    *reinterpret_cast<double*>(ptr) = data.extra_counter_values[i];
    ptr += sizeof(double);
  }
  return id;
}

template <>
TrackEventData TokenizedObjectStore::Extract<TrackEventData>(
    const TimestampedEvent& event,
    BumpAllocator::AllocId id) {
  auto* cmp = static_cast<CompressedTrackEventData*>(allocator_.GetPointer(id));
  TrackEventData ted(ExtractTracePacketData(event, id, cmp->intern_blob_index,
                                            cmp->intern_seq_index,
                                            cmp->intern_blob_offset));

  uint8_t* ptr =
      reinterpret_cast<uint8_t*>(cmp) + sizeof(CompressedTracePacketData);
  if (cmp->has_thread_instruction_count) {
    ted.thread_instruction_count = *reinterpret_cast<int64_t*>(ptr);
    ptr += sizeof(int64_t);
  }
  if (cmp->has_thread_timestamp) {
    ted.thread_timestamp = *reinterpret_cast<int64_t*>(ptr);
    ptr += sizeof(int64_t);
  }
  if (cmp->has_counter_value) {
    ted.counter_value = *reinterpret_cast<double*>(ptr);
    ptr += sizeof(double);
  }
  for (uint32_t i = 0; i < cmp->extra_counter_count; ++i) {
    ted.extra_counter_values[i] = *reinterpret_cast<double*>(ptr);
    ptr += sizeof(double);
  }
  return ted;
}

uint32_t TokenizedObjectStore::AppendTracePacketData(
    TimestampedEvent& event,
    TracePacketData data,
    BumpAllocator::AllocId id,
    uint16_t& interm_blob_index,
    uint16_t& intern_seq_index) {
  static constexpr uint32_t kMaxMessageLength =
      protozero::proto_utils::kMaxMessageLength;
  static_assert(kMaxMessageLength <= TimestampedEvent::kMaxVariantValue,
                "Packet length must fit in variant field");

  PERFETTO_CHECK(data.packet.size() <= kMaxMessageLength);
  event.variant = static_cast<uint32_t>(data.packet.size());

  auto blob_intern_result = InternTraceBlob(id, data.packet);
  interm_blob_index = blob_intern_result.first;
  intern_seq_index = InternSeqState(id, std::move(data.sequence_state));
  return blob_intern_result.second;
}

TracePacketData TokenizedObjectStore::ExtractTracePacketData(
    const TimestampedEvent& event,
    BumpAllocator::AllocId id,
    uint16_t intern_blob_index,
    uint16_t intern_seq_index,
    uint32_t intern_blob_offset) {
  InterningChunk& chunk = GetInterningChunk(id);
  InternedBlob& interned = chunk.blobs[intern_blob_index];
  TraceBlobView tbv(interned.blob, interned.offset + intern_blob_offset,
                    event.variant);
  PERFETTO_CHECK(interned.refcount > 0);
  if (--interned.refcount == 0) {
    interned.blob.reset();
  }
  InternedSequenceState& interned_seq = chunk.seq_states[intern_seq_index];
  auto seq_state = interned_seq.seq_state;
  PERFETTO_CHECK(interned_seq.refcount > 0);
  if (--interned_seq.refcount == 0) {
    interned_seq.seq_state.reset();
  }
  return TracePacketData{std::move(tbv), std::move(seq_state)};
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

std::pair<uint16_t, uint32_t> TokenizedObjectStore::InternTraceBlob(
    BumpAllocator::AllocId id,
    const TraceBlobView& tbv) {
  InterningChunk& chunk = GetInterningChunk(id);
  auto add_new_blob = [&chunk, &tbv]() {
    chunk.blobs.emplace_back(InternedBlob{tbv.blob(), tbv.offset(), 1u});
    PERFETTO_CHECK(chunk.blobs.size() <= std::numeric_limits<uint16_t>::max());

    uint16_t last_idx = static_cast<uint16_t>(chunk.blobs.size() - 1);
    if (!tbv.is_whole_blob()) {
      chunk.blob_compare_index = last_idx;
    }
    return std::make_pair(last_idx, 0);
  };

  if (chunk.blob_compare_index >= chunk.blobs.size()) {
    return add_new_blob();
  }

  auto& interned = chunk.blobs[chunk.blob_compare_index];
  if (interned.blob != tbv.blob()) {
    return add_new_blob();
  }

  PERFETTO_CHECK(interned.offset <= tbv.offset());
  size_t rel_offset = tbv.offset() - interned.offset;
  if (rel_offset > kMaxOffsetFromInternedBlob) {
    return add_new_blob();
  }
  interned.refcount++;
  return std::make_pair(chunk.blob_compare_index, rel_offset);
}

uint16_t TokenizedObjectStore::InternSeqState(
    BumpAllocator::AllocId id,
    RefPtr<PacketSequenceStateGeneration> ptr) {
  // Look back at most 32 elements. This should be far enough in most cases
  // unless either: a) we are essentially round-robining between >32 sequences
  // b) we are churning through generations. Either case seems patahlogical.
  InterningChunk& chunk = GetInterningChunk(id);
  size_t lookback = std::min<size_t>(32, chunk.seq_states.size());
  for (uint32_t i = 0; i < lookback; ++i) {
    uint16_t idx = static_cast<uint16_t>(chunk.seq_states.size() - 1 - i);
    auto& interned = chunk.seq_states.at(idx);
    if (interned.seq_state == ptr) {
      interned.refcount++;
      return idx;
    }
  }
  chunk.seq_states.emplace_back(InternedSequenceState{std::move(ptr), 1u});
  return static_cast<uint16_t>(chunk.seq_states.size() - 1);
}

void TokenizedObjectStore::FreeMemory() {
  interning_chunks_.erase_front(allocator_.EraseFrontFreeChunks());
}

}  // namespace trace_processor
}  // namespace perfetto
