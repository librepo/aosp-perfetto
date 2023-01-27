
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
#ifndef SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_DESCRIPTORS_H_
#define SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_DESCRIPTORS_H_
#include <deque>
#include "perfetto/base/logging.h"
#include "src/trace_processor/importers/common/parser_types.h"
namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {
struct CompressionDescriptor {
 public:
  // Most rightmost 28 bits are used to store lenght, next are 28 bits for
  // offset and the left 8 bits are for index.
  // [2b - blob index][6b - sequence index][28b - length][28b - offset]
  static constexpr uint8_t kBitsForOffset = 28;
  static constexpr uint8_t kBitsForLength = 28;
  static constexpr uint8_t kBitsForSequenceIndex = 6;
  static constexpr uint8_t kBitsForBlobIndex = 2;
  static constexpr uint8_t kBitsTotal = kBitsForBlobIndex +
                                        kBitsForSequenceIndex + kBitsForOffset +
                                        kBitsForLength;
  static constexpr uint8_t kOffsetShift = 0;
  static constexpr uint8_t kLengthShift = kOffsetShift + kBitsForOffset;
  static constexpr uint8_t kSequenceIndexShift = kLengthShift + kBitsForLength;
  static constexpr uint8_t kBlobIndexShift =
      kSequenceIndexShift + kBitsForSequenceIndex;
  CompressionDescriptor(uint8_t blob_index,
                        uint8_t seq_index,
                        uint32_t offset,
                        uint32_t length)
      : packed_(ComputePacked(blob_index, seq_index, offset, length)) {}
  uint8_t blob_index() const {
    return ExtractFromPacked<uint8_t>(kBitsForBlobIndex, kBlobIndexShift);
  }
  uint8_t seq_index() const {
    return ExtractFromPacked<uint8_t>(kBitsForSequenceIndex,
                                      kSequenceIndexShift);
  }
  uint32_t length() const {
    return ExtractFromPacked<uint32_t>(kBitsForLength, kLengthShift);
  }
  uint32_t offset() const {
    return ExtractFromPacked<uint32_t>(kBitsForOffset, kOffsetShift);
  }

 private:
  static uint64_t ComputePacked(uint8_t blob_index,
                                uint8_t seq_index,
                                uint32_t offset,
                                uint32_t length) {
    static_assert(kBitsTotal == 64, "Wrong bitpacking sizes.");
    PERFETTO_DCHECK(FitsInBits(blob_index, kBitsForBlobIndex));
    PERFETTO_DCHECK(FitsInBits(seq_index, kBitsForSequenceIndex));
    PERFETTO_DCHECK(FitsInBits(offset, kBitsForOffset));
    PERFETTO_DCHECK(FitsInBits(length, kBitsForLength));
    uint64_t packed = 0;
    packed |= static_cast<uint64_t>(blob_index) << kBlobIndexShift;
    packed |= static_cast<uint64_t>(seq_index) << kSequenceIndexShift;
    packed |= static_cast<uint64_t>(offset) << kOffsetShift;
    packed |= static_cast<uint64_t>(length) << kLengthShift;
    return packed;
  }
  template <typename T>
  T ExtractFromPacked(uint8_t bits, uint8_t shift) const {
    return static_cast<T>(packed_ >> shift & ((1ull << bits) - 1));
  }
  static bool FitsInBits(uint64_t value, uint8_t bits) {
    PERFETTO_DCHECK(bits > 0);
    return value < (1ull << bits);
  }
  uint64_t packed_ = 0;
};
// Stores details of TrackEventData: presence of attributes and the
// lenght of the array.
struct TrackEventDataDescriptor {
 public:
  explicit TrackEventDataDescriptor(const TrackEventData& ted)
      : TrackEventDataDescriptor(ted.thread_timestamp.has_value(),
                                 ted.thread_instruction_count.has_value(),
                                 ted.CountNumCounterValues()) {}
  bool HasThreadTimestamp() const {
    return (packed_value_ >> kThreadTimestampIdx) & 1;
  }
  bool HasThreadInstructionCount() const {
    return (packed_value_ >> kThreadInstructionIdx) & 1;
  }
  uint64_t NumberOfCounterValues() const {
    static constexpr uint64_t kMaxCounterValues = 1
                                                  << (kCounterValueMaxIdx + 1);
    static_assert(TrackEventData::kMaxNumExtraCounters <= kMaxCounterValues,
                  "kMaxNumExtraCounters can't be compressed properly");
    return packed_value_ & (kMaxCounterValues - 1);
  }

 private:
  static constexpr uint64_t kCounterValueMaxIdx = 2;
  static constexpr uint64_t kThreadTimestampIdx = kCounterValueMaxIdx + 1;
  static constexpr uint64_t kThreadInstructionIdx = kThreadTimestampIdx + 1;

  TrackEventDataDescriptor(bool has_tts, bool has_tic, uint64_t num_counters)
      : packed_value_(GetPacketValue(has_tts, has_tic, num_counters)) {
    PERFETTO_DCHECK(num_counters <= TrackEventData::kMaxNumExtraCounters);
  }

  static constexpr uint64_t GetPacketValue(bool has_tts,
                                           bool has_tic,
                                           uint64_t num_counters) {
    uint64_t value = 0;
    value |= num_counters;
    value |= static_cast<uint64_t>(has_tts) << kThreadTimestampIdx;
    value |= static_cast<uint64_t>(has_tic) << kThreadInstructionIdx;
    return value;
  }

  // uint8_t would be enough to hold all of the required data, but we need 8
  // bytes type for alignment.
  uint64_t packed_value_ = 0;
};
}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_DESCRIPTORS_H_
