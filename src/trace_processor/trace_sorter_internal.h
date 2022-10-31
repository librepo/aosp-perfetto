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

#ifndef SRC_TRACE_PROCESSOR_TRACE_SORTER_INTERNAL_H_
#define SRC_TRACE_PROCESSOR_TRACE_SORTER_INTERNAL_H_

#include <cstdint>
#include <deque>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/parser_types.h"

namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {

struct Compressed {
  bool trace_blob_view;
  bool sequence_state;
};

struct PtrAndCompressed {
  char* ptr;
  Compressed compressed;
};

struct DataVectors {
  std::vector<RefPtr<TraceBlob>>* blobs;
  std::vector<RefPtr<PacketSequenceStateGeneration>>* sequences;
};

// Moves object to the specified pointer and returns the pointer to the space
// behind it.
template <typename T>
char* AppendUnchecked(char* ptr, T value) {
  PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(ptr) % alignof(T) == 0);
  new (ptr) T(std::move(value));
  return ptr + sizeof(T);
}

// Evicts object the the specified pointer, which now points to the space behind
// it.
template <typename T>
T EvictUnchecked(char** ptr) {
  PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(*ptr) % alignof(T) == 0);
  T* type_ptr = reinterpret_cast<T*>(*ptr);
  T out(std::move(*type_ptr));
  type_ptr->~T();
  *ptr += sizeof(T);
  return out;
}

// Adds and removes object of the type from queue memory. Can be overriden
// for more specific functionality related to a type. All child classes
// should implement the same interface.
template <typename T>
class TypedMemoryAccessor {
 public:
  static PtrAndCompressed Append(char* ptr, T value, DataVectors) {
    return {AppendUnchecked(ptr, std::move(value)), {false, false}};
  }
  static T Evict(PtrAndCompressed* ptr_and_comp, DataVectors) {
    return EvictUnchecked<T>(&ptr_and_comp->ptr);
  }
  static uint64_t AppendSize() { return sizeof(T); }
};

template <typename T>
PtrAndCompressed TypedAppend(char* ptr, T value, DataVectors data_vecs) {
  return TypedMemoryAccessor<T>::Append(ptr, std::move(value), data_vecs);
}

template <>
class TypedMemoryAccessor<TracePacketData> {
 public:
  static PtrAndCompressed Append(char* ptr,
                                 TracePacketData value,
                                 DataVectors data_vecs) {
    base::Optional<uint64_t> blob_id = FindBlobIndex(value.packet, data_vecs);
    base::Optional<uint64_t> seq_id =
        FindSequenceIndex(value.sequence_state, data_vecs);

    TracePacketDataDescriptor desc(blob_id.value_or(0), seq_id.value_or(0),
                                   value.packet);

    ptr = AppendUnchecked(ptr, desc);

    Compressed compressed{true, true};
    if (!blob_id.has_value()) {
      // PERFETTO_ELOG("Not compressed");
      ptr = AppendUnchecked(ptr, std::move(value.packet));
      compressed.trace_blob_view = false;
    }

    if (!seq_id.has_value()) {
      ptr = AppendUnchecked(ptr, std::move(value.sequence_state));
      compressed.sequence_state = false;
    }

    return {ptr, compressed};
  }

  static TracePacketData Evict(PtrAndCompressed* ptr_and_comp,
                               DataVectors data_vecs) {
    auto desc = EvictUnchecked<TracePacketDataDescriptor>(&ptr_and_comp->ptr);

    TraceBlobView tbv;
    if (ptr_and_comp->compressed.trace_blob_view) {
      RefPtr<TraceBlob> blob = data_vecs.blobs->at(desc.blob_index());
      if (blob.get() == nullptr) {
        tbv = TraceBlobView();
      } else {
        tbv = TraceBlobView(blob, static_cast<uint32_t>(desc.offset()),
                            static_cast<uint32_t>(desc.length()));
      }
    } else {
      tbv = EvictUnchecked<TraceBlobView>(&ptr_and_comp->ptr);
    }

    RefPtr<PacketSequenceStateGeneration> seq;
    if (ptr_and_comp->compressed.sequence_state) {
      seq = data_vecs.sequences->at(desc.seq_index());
    } else {
      seq = EvictUnchecked<RefPtr<PacketSequenceStateGeneration>>(
          &ptr_and_comp->ptr);
    }

    return {std::move(tbv), seq};
  }

  static uint64_t AppendSize() {
    return sizeof(TracePacketDataDescriptor) + sizeof(TracePacketData);
  }

 private:
  // Stores values used to construct TraceBlobView: offset into TraceBlob,
  // length of TraceBlobView and index to vector of pointers to TraceBlobs.
  // Offset and lenght both take at most 28 bits and index 8 bits.
  struct TracePacketDataDescriptor {
   public:
    // Most rightmost 28 bits are used to store lenght, next are 28 bits for
    // offset and the left 8 bits are for index.
    // [2b - blob index][6b - sequence index][28b - length][28b - offset]
    static constexpr uint8_t kBitsForBlobIndex = 2;
    static constexpr uint8_t kBitsForSequenceIndex = 6;
    static constexpr uint8_t kBitsForOffsetAndLength = 28;

    static constexpr uint8_t kLengthShift = kBitsForOffsetAndLength;
    static constexpr uint8_t kSequenceIndexShift =
        kLengthShift + kBitsForOffsetAndLength;
    static constexpr uint8_t kBlobIndexShift =
        kSequenceIndexShift + kBitsForSequenceIndex;

    TracePacketDataDescriptor(uint64_t blob_index,
                              uint64_t seq_index,
                              uint64_t offset,
                              uint64_t length)
        : packed_(GetPackedValue(blob_index, seq_index, offset, length)) {
      static_assert(
          (kBitsForBlobIndex + kBitsForSequenceIndex + kBitsForOffsetAndLength +
           kBitsForOffsetAndLength) == (sizeof(packed_) * 8),
          "Wrong bitpacking sizes.");

      PERFETTO_DCHECK(FitsInBits(blob_index, kBitsForBlobIndex));
      PERFETTO_DCHECK(FitsInBits(seq_index, kBitsForSequenceIndex));
      PERFETTO_DCHECK(FitsInBits(offset, kBitsForOffsetAndLength));
      PERFETTO_DCHECK(FitsInBits(length, kBitsForOffsetAndLength));
    }

    TracePacketDataDescriptor(uint64_t blob_index,
                              uint64_t seq_index,
                              const TraceBlobView& tbv)
        : TracePacketDataDescriptor(blob_index,
                                    seq_index,
                                    tbv.offset(),
                                    tbv.length()) {}

    uint64_t blob_index() const { return packed_ >> kBlobIndexShift; }

    uint64_t seq_index() const {
      return (packed_ >> kSequenceIndexShift) &
             MaskForBits(kBitsForSequenceIndex);
    }

    uint64_t length() const {
      return (packed_ >> kLengthShift) & MaskForBits(kBitsForOffsetAndLength);
    }

    uint64_t offset() const {
      return packed_ & MaskForBits(kBitsForOffsetAndLength);
    }

   private:
    static constexpr uint64_t GetPackedValue(uint64_t blob_index,
                                             uint64_t seq_index,
                                             uint64_t offset,
                                             uint64_t length) {
      return (blob_index << kBlobIndexShift) |
             (seq_index << kSequenceIndexShift) | (length << kLengthShift) |
             offset;
    }

    static bool FitsInBits(uint64_t value, uint8_t bits) {
      PERFETTO_DCHECK(bits > 0);
      return value < (1 << bits);
    }

    static constexpr uint64_t MaskForBits(uint8_t bits) {
      return (1 << bits) - 1;
    }

    uint64_t packed_ = 0;
  };
  static constexpr uint32_t kMaxBlobIndexSize =
      (1 << TracePacketDataDescriptor::kBitsForBlobIndex);
  static constexpr uint32_t kMaxSequenceIndexSize =
      (1 << TracePacketDataDescriptor::kBitsForSequenceIndex);

  static base::Optional<uint64_t> FindSeqIndex(
      RefPtr<PacketSequenceStateGeneration> seq,
      std::vector<RefPtr<PacketSequenceStateGeneration>>* seqs) {
    auto iter = std::find(seqs->begin(), seqs->end(), seq);
    if (iter != seqs->end()) {
      return uint64_t(iter - seqs->begin());
    }
    return base::nullopt;
  }

  static base::Optional<uint64_t> FindBlobIndex(const TraceBlobView& tbv,
                                                DataVectors data_vecs) {
    if (!data_vecs.blobs->empty() && data_vecs.blobs->back() == tbv.blob()) {
      return data_vecs.blobs->size() - 1;
    }

    if (data_vecs.blobs->size() >= kMaxBlobIndexSize) {
    PERFETTO_ELOG("Failed to fill block %zu", tbv.blob()->size());
      //               PERFETTO_FATAL("fmt, ...");
      return base::nullopt;
    }

    PERFETTO_ELOG("%p %p", static_cast<void*>(tbv.blob()->data()),
                  static_cast<void*>(data_vecs.blobs->empty()
                                         ? nullptr
                                         : data_vecs.blobs->back()->data()));
    data_vecs.blobs->emplace_back(tbv.blob());
    return data_vecs.blobs->size() - 1;
  }

  static base::Optional<uint64_t> FindSequenceIndex(
      const RefPtr<PacketSequenceStateGeneration>& seq,
      DataVectors data_vecs) {
    auto seq_index = FindSeqIndex(seq, data_vecs.sequences);
    if (seq_index.has_value()) {
      return seq_index.value();
    }

    if (data_vecs.sequences->size() >= kMaxSequenceIndexSize) {
      return base::nullopt;
    }

    data_vecs.sequences->insert(data_vecs.sequences->end(), seq);
    return data_vecs.sequences->size() - 1;
  }
};

// Responsibe for accessing memory in the queue related to TrackEventData.
// Appends the struct more efficiently by compressing and decompressing some
// of TrackEventData attributes.
template <>
class TypedMemoryAccessor<TrackEventData> {
 public:
  static PtrAndCompressed Append(char* ptr,
                                 TrackEventData ted,
                                 DataVectors data_vecs) {
    auto ted_desc = TrackEventDataDescriptor(ted);
    ptr = AppendUnchecked(ptr, ted_desc);

    auto ptr_and_comp =
        TypedAppend(ptr, std::move(ted.trace_packet_data), data_vecs);

    ptr = AppendUnchecked(ptr_and_comp.ptr, ted.counter_value);
    if (ted_desc.HasThreadTimestamp()) {
      ptr = AppendUnchecked(ptr, ted.thread_timestamp.value());
    }
    if (ted_desc.HasThreadInstructionCount()) {
      ptr = AppendUnchecked(ptr, ted.thread_instruction_count.value());
    }
    for (uint32_t i = 0; i < ted_desc.NumberOfCounterValues(); i++) {
      ptr = AppendUnchecked(ptr, ted.extra_counter_values[i]);
    }
    return {ptr, ptr_and_comp.compressed};
  }

  static TrackEventData Evict(PtrAndCompressed* ptr_and_comp,
                              DataVectors data_vecs) {
    auto ted_desc =
        EvictUnchecked<TrackEventDataDescriptor>(&ptr_and_comp->ptr);

    auto tpd =
        TypedMemoryAccessor<TracePacketData>::Evict(ptr_and_comp, data_vecs);
    TrackEventData ted(std::move(tpd));

    ted.counter_value = EvictUnchecked<double>(&ptr_and_comp->ptr);
    if (ted_desc.HasThreadTimestamp()) {
      ted.thread_timestamp = EvictUnchecked<int64_t>(&ptr_and_comp->ptr);
    }
    if (ted_desc.HasThreadInstructionCount()) {
      ted.thread_instruction_count =
          EvictUnchecked<int64_t>(&ptr_and_comp->ptr);
    }
    for (uint32_t i = 0; i < ted_desc.NumberOfCounterValues(); i++) {
      ted.extra_counter_values[i] = EvictUnchecked<double>(&ptr_and_comp->ptr);
    }
    return ted;
  }

  static uint64_t AppendSize() {
    return sizeof(uint64_t) + sizeof(TrackEventData);
  }

 private:
  // Stores details of TrackEventData: presence of attributes and the
  // lenght of the array.
  struct TrackEventDataDescriptor {
   public:
    static constexpr uint64_t kBitsForCounterValues = 4;
    static constexpr uint64_t kThreadTimestampMask =
        1 << (kBitsForCounterValues + 1);
    static constexpr uint64_t kThreadInstructionCountMask =
        1 << kBitsForCounterValues;

    TrackEventDataDescriptor(bool has_thread_timestamp,
                             bool has_thread_instruction_count,
                             uint64_t number_of_counter_values)
        : packed_value_(GetPacketValue(has_thread_timestamp,
                                       has_thread_instruction_count,
                                       number_of_counter_values)) {
      PERFETTO_DCHECK(number_of_counter_values <=
                      TrackEventData::kMaxNumExtraCounters);
    }

    explicit TrackEventDataDescriptor(const TrackEventData& ted)
        : TrackEventDataDescriptor(ted.thread_timestamp.has_value(),
                                   ted.thread_instruction_count.has_value(),
                                   CountNumberOfCounterValues(ted)) {
      static_assert(
          TrackEventData::kMaxNumExtraCounters < (1 << kBitsForCounterValues),
          "kMaxNumExtraCounters can't be compressed properly");
    }

    static uint64_t CountNumberOfCounterValues(const TrackEventData& ted) {
      uint32_t num = 0;
      for (; num < TrackEventData::kMaxNumExtraCounters; ++num) {
        if (std::equal_to<double>()(ted.extra_counter_values[num], 0)) {
          break;
        }
      }
      return num;
    }

    static uint64_t GetPacketValue(bool has_thread_timestamp,
                                   bool has_thread_instruction_count,
                                   uint64_t number_of_counter_values) {
      return (static_cast<uint64_t>(has_thread_timestamp)
              << (kBitsForCounterValues + 1)) |
             (static_cast<uint64_t>(has_thread_instruction_count)
              << kBitsForCounterValues) |
             number_of_counter_values;
    }

    bool HasThreadTimestamp() const {
      return static_cast<bool>(packed_value_ & kThreadTimestampMask);
    }

    bool HasThreadInstructionCount() const {
      return static_cast<bool>(packed_value_ & kThreadInstructionCountMask);
    }

    uint64_t NumberOfCounterValues() const {
      return static_cast<uint64_t>(
          packed_value_ & static_cast<uint64_t>(~(3 << kBitsForCounterValues)));
    }

    uint64_t AppendedSize() const {
      return 8l * (/*counter_value*/ 1 + HasThreadTimestamp() +
                   HasThreadInstructionCount() + NumberOfCounterValues());
    }

   private:
    // uint8_t would be enough to hold all of the required data, but we need 8
    // bytes type for alignment.
    uint64_t packed_value_ = 0;
  };
};

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_TRACE_SORTER_INTERNAL_H_
