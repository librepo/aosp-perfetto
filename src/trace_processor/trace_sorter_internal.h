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

#include <deque>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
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
  Compressed comp;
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

// Stores values used to construct TraceBlobView: offset into TraceBlob,
// length of TraceBlobView and index to vector of pointers to TraceBlobs. Offset
// and lenght both take at most 28 bits and index 8 bits.
struct TraceBlobViewDescriptor {
 public:
  // Most rightmost 28 bits are used to store lenght, next are 28 bits for
  // offset and the left 8 bits are for index.
  static constexpr uint64_t kBitsForOffsetAndLength = 28;
  static constexpr uint64_t kBitsForIndex = 8;
  static constexpr uint64_t kLenghtMask = (1lu << kBitsForOffsetAndLength) - 1;
  static constexpr uint64_t kOffsetMask = kLenghtMask
                                          << kBitsForOffsetAndLength;

  TraceBlobViewDescriptor(uint64_t blob_index, uint64_t offset, uint64_t length)
      : packed_value_((blob_index << (2 * kBitsForOffsetAndLength)) |
                      (offset << kBitsForOffsetAndLength) | length) {
    PERFETTO_DCHECK(blob_index <= (1 << kBitsForIndex));
    PERFETTO_DCHECK(offset <= (1 << kBitsForOffsetAndLength));
    PERFETTO_DCHECK(length <= (1 << kBitsForOffsetAndLength));
  }

  TraceBlobViewDescriptor(uint64_t blob_index, const TraceBlobView& tbv)
      : TraceBlobViewDescriptor(blob_index, tbv.offset(), tbv.length()) {}

  uint64_t blob_index() const {
    return packed_value_ >> 2 * kBitsForOffsetAndLength;
  }

  uint64_t length() const { return packed_value_ & kLenghtMask; }

  uint64_t offset() const {
    return (packed_value_ & kOffsetMask) >> kBitsForOffsetAndLength;
  }

 private:
  uint64_t packed_value_ = 0;
};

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
  static uint64_t AppendSize(const T&,
                             DataVectors,
                             base::Optional<Compressed> = base::nullopt) {
    return static_cast<uint64_t>(sizeof(T));
  }
};

template <>
class TypedMemoryAccessor<TraceBlobView> {
 public:
  static PtrAndCompressed Append(char* ptr,
                                 TraceBlobView tbv,
                                 DataVectors data_vecs) {
    if (!TypedMemoryAccessor<TraceBlobView>::TraceBlobViewCompressed(
            data_vecs.blobs)) {
      return {AppendUnchecked(ptr, std::move(tbv)), {false, false}};
    }
    return {AppendUnchecked(
                ptr, TraceBlobViewDescriptor(
                         FindBlobIndex(tbv.blob(), data_vecs.blobs), tbv)),
            {true, false}};
  }
  static TraceBlobView Evict(PtrAndCompressed* ptr_and_comp,
                             DataVectors data_vecs) {
    if (!ptr_and_comp->comp.trace_blob_view) {
      PERFETTO_DCHECK(
          !TypedMemoryAccessor<TraceBlobView>::TraceBlobViewCompressed(
              data_vecs.blobs));
      return EvictUnchecked<TraceBlobView>(&ptr_and_comp->ptr);
    }
    auto tbc_desc = EvictUnchecked<TraceBlobViewDescriptor>(&ptr_and_comp->ptr);
    RefPtr<TraceBlob> blob =
        data_vecs.blobs->at(static_cast<size_t>(tbc_desc.blob_index()));
    if (!blob) {
      return TraceBlobView();
    }
    return TraceBlobView(blob, static_cast<uint32_t>(tbc_desc.offset()),
                         static_cast<uint32_t>(tbc_desc.length()));
  }
  static uint64_t AppendSize(
      const TraceBlobView&,
      DataVectors data_vecs,
      base::Optional<Compressed> compressed = base::nullopt) {
    if (compressed.has_value()) {
      if (compressed.value().trace_blob_view) {
        return static_cast<uint64_t>(sizeof(TraceBlobViewDescriptor));
      }
      return static_cast<uint64_t>(sizeof(TraceBlobView));
    }
    if (PERFETTO_UNLIKELY(
            !TypedMemoryAccessor<TraceBlobView>::TraceBlobViewCompressed(
                data_vecs.blobs))) {
      return static_cast<uint64_t>(sizeof(TraceBlobView));
    }
    return static_cast<uint64_t>(sizeof(TrackEventDataDescriptor));
  }

  static bool TraceBlobViewCompressed(std::vector<RefPtr<TraceBlob>>* blobs) {
    return !PERFETTO_UNLIKELY(blobs->size() > kMaxBlobsSize);
  }

 private:
  static constexpr uint32_t kMaxBlobsSize = 255;
  static uint64_t FindBlobIndex(RefPtr<TraceBlob> blob,
                                std::vector<RefPtr<TraceBlob>>* blobs) {
    if (!blobs->empty() && blobs->back() == blob) {
      return blobs->size() - 1;
    }
    blobs->insert(blobs->end(), blob);
    return blobs->size() - 1;
  }
};

// template <>
// class TypedMemoryAccessor<RefPtr<PacketSequenceStateGeneration>> {
//  public:
//   static PtrAndCompressed Append(char* ptr,
//                                  RefPtr<PacketSequenceStateGeneration> seq,
//                                  DataVectors data_vecs) {
//     PERFETTO_ELOG("Seq append");
//     uint64_t id = FindSeqIndex(seq, data_vecs.sequences);
//     if (PERFETTO_UNLIKELY(id >= 1 << sizeof(uint8_t))) {
//       PERFETTO_ELOG("Seq append uncompressed");
//       return {AppendUnchecked(ptr, std::move(seq)), false, false};
//     }
//     return {AppendUnchecked(ptr, std::move(static_cast<uint8_t>(id))), false,
//             true};
//   }
//   static RefPtr<PacketSequenceStateGeneration> Evict(
//       PtrAndCompressed* ptr_and_comp,
//       DataVectors data_vecs) {
//     PERFETTO_ELOG("Seq evict");
//     if (!ptr_and_comp->seq_compressed) {
//       PERFETTO_ELOG("Seq evict uncompressed");
//       return EvictUnchecked<RefPtr<PacketSequenceStateGeneration>>(
//           &ptr_and_comp->ptr);
//     }
//     auto id = EvictUnchecked<uint8_t>(&ptr_and_comp->ptr);
//     return data_vecs.sequences->at(static_cast<size_t>(id));
//   }

//   static uint64_t AppendSize(const RefPtr<PacketSequenceStateGeneration>&,
//                              DataVectors, base::Optional<bool> =
//                              base::nullopt) {
//     return
//     static_cast<uint64_t>(sizeof(RefPtr<PacketSequenceStateGeneration>));
//   }

//  private:
//   static uint64_t FindSeqIndex(
//       RefPtr<PacketSequenceStateGeneration> seq,
//       std::vector<RefPtr<PacketSequenceStateGeneration>>* seqs) {
//     auto iter = std::find(seqs->begin(), seqs->end(), seq);
//     if (iter != seqs->end()) {
//       return uint64_t(iter - seqs->begin());
//     }
//     seqs->insert(seqs->end(), seq);
//     return seqs->size() - 1;
//   }
// };

template <>
class TypedMemoryAccessor<TracePacketData> {
 public:
  static PtrAndCompressed Append(char* ptr,
                                 TracePacketData value,
                                 DataVectors data_vecs) {
    auto seq_ptr_and_comp =
        TypedMemoryAccessor<RefPtr<PacketSequenceStateGeneration>>::Append(
            ptr, value.sequence_state, data_vecs);
    auto tbv_ptr_and_comp = TypedMemoryAccessor<TraceBlobView>::Append(
        seq_ptr_and_comp.ptr, std::move(value.packet), data_vecs);
    return {tbv_ptr_and_comp.ptr,
            {tbv_ptr_and_comp.comp.trace_blob_view,
             seq_ptr_and_comp.comp.sequence_state}};
  }

  static TracePacketData Evict(PtrAndCompressed* ptr_and_comp,
                               DataVectors data_vecs) {
    auto seq =
        TypedMemoryAccessor<RefPtr<PacketSequenceStateGeneration>>::Evict(
            ptr_and_comp, data_vecs);
    return {TypedMemoryAccessor<TraceBlobView>::Evict(ptr_and_comp, data_vecs),
            seq};
  }

  static uint64_t AppendSize(
      const TracePacketData& tpd,
      DataVectors data_vecs,
      base::Optional<Compressed> compressed = base::nullopt) {
    return TypedMemoryAccessor<RefPtr<PacketSequenceStateGeneration>>::
               AppendSize(tpd.sequence_state, data_vecs, compressed) +
           TypedMemoryAccessor<TraceBlobView>::AppendSize(tpd.packet, data_vecs,
                                                          compressed);
  }
};

template <>
class TypedMemoryAccessor<FtraceEventData> {
 public:
  static PtrAndCompressed Append(char* ptr,
                                 FtraceEventData value,
                                 DataVectors data_vecs) {
    auto seq_ptr_and_comp =
        TypedMemoryAccessor<RefPtr<PacketSequenceStateGeneration>>::Append(
            ptr, value.sequence_state, data_vecs);
    auto tbv_ptr_and_comp = TypedMemoryAccessor<TraceBlobView>::Append(
        seq_ptr_and_comp.ptr, std::move(value.event), data_vecs);
    return {tbv_ptr_and_comp.ptr,
            {tbv_ptr_and_comp.comp.trace_blob_view,
             seq_ptr_and_comp.comp.sequence_state}};
  }

  static FtraceEventData Evict(PtrAndCompressed* ptr_and_comp,
                               DataVectors data_vecs) {
    auto seq =
        TypedMemoryAccessor<RefPtr<PacketSequenceStateGeneration>>::Evict(
            ptr_and_comp, data_vecs);
    return {TypedMemoryAccessor<TraceBlobView>::Evict(ptr_and_comp, data_vecs),
            seq};
  }

  static uint64_t AppendSize(
      const FtraceEventData& tpd,
      DataVectors data_vecs,
      base::Optional<Compressed> compressed = base::nullopt) {
    return TypedMemoryAccessor<RefPtr<PacketSequenceStateGeneration>>::
               AppendSize(tpd.sequence_state, data_vecs, compressed) +
           TypedMemoryAccessor<TraceBlobView>::AppendSize(tpd.event, data_vecs,
                                                          compressed);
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

    auto ptr_and_comp = TypedMemoryAccessor<TracePacketData>::Append(
        ptr, {std::move(ted.packet), std::move(ted.sequence_state)}, data_vecs);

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
    return {ptr, ptr_and_comp.comp};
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

  static uint64_t AppendSize(
      const TrackEventData& value,
      DataVectors data_vecs,
      base::Optional<Compressed> compressed = base::nullopt) {
    return static_cast<uint64_t>(sizeof(TrackEventDataDescriptor)) +
           TrackEventDataDescriptor(value).AppendedSize() +
           TypedMemoryAccessor<TracePacketData>::AppendSize({}, data_vecs,
                                                            compressed);
  }
};

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_TRACE_SORTER_INTERNAL_H_
