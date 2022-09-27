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

#ifndef SRC_TRACE_PROCESSOR_TRACE_SORTER_QUEUE_H_
#define SRC_TRACE_PROCESSOR_TRACE_SORTER_QUEUE_H_

#include <deque>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/parser_types.h"

namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {

// 1MB is good tradeoff between having big enough memory blocks so that we don't
// need to often append and remove blocks for big traces, but small enough to
// not overuse memory for small traces.
static constexpr uint32_t kDefaultSize = 1 * 1024 * 1024;  // 1MB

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

// Used for storing the data for all different packet data types.
class VariadicQueue {
 public:
  VariadicQueue() : VariadicQueue(kDefaultSize) {}
  ~VariadicQueue() {
    // These checks verify that we evicted all elements from this queue. This is
    // important as we need to call the destructor to make sure we're not
    // leaking memory.
    FreeMemory();
    PERFETTO_CHECK(mem_blocks_.size() == 1);
    PERFETTO_CHECK(mem_blocks_.back().empty());
  }

  VariadicQueue(const VariadicQueue&) = delete;
  VariadicQueue& operator=(const VariadicQueue&) = delete;

  VariadicQueue(VariadicQueue&&) = default;
  VariadicQueue& operator=(VariadicQueue&&) noexcept = default;

  // Moves packet data type to the end of the queue storage.
  template <typename T>
  uint32_t Append(T value) {
    size_t size = Block::SizeInBlock<T>(value);
    auto& back_block = FetchAppendBlock(size);
    return GlobalMemOffsetFromLastBlockOffset(
        back_block.Append(std::move(value)));
  }

  // Moves object out of queue storage.
  template <typename T>
  T Evict(uint32_t global_offset) {
    uint32_t block = (global_offset / block_size_) - deleted_blocks_;
    uint32_t block_offset = global_offset % block_size_;
    return mem_blocks_[block].Evict<T>(block_offset);
  }

  // Clears the empty front of queue storage.
  void FreeMemory() {
    while (mem_blocks_.size() > 1 && mem_blocks_.front().empty()) {
      mem_blocks_.pop_front();
      deleted_blocks_++;
    }
  }

  // Returns the offset value in which new element can be stored.
  uint32_t NextOffset() const {
    PERFETTO_DCHECK(!mem_blocks_.empty());
    return GlobalMemOffsetFromLastBlockOffset(mem_blocks_.back().offset());
  }

  static VariadicQueue VariadicQueueForTesting(uint32_t size) {
    return VariadicQueue(size);
  }

 private:
  // Implementation note: this class stores an extra 8 bytes in debug builds to
  // store the size of the type stored inside.
  class Block {
   public:
    explicit Block(uint32_t block_size)
        : size_(block_size),
          storage_(
              base::AlignedAllocTyped<uint64_t>(size_ / sizeof(uint64_t))) {}

    bool HasSpace(size_t size) const { return size <= size_ - offset_; }

    char* LocatePtr(size_t size) {
      PERFETTO_DCHECK(offset_ % 8 == 0);
      PERFETTO_DCHECK(HasSpace(size));

      char* storage_begin_ptr = reinterpret_cast<char*>(storage_.get());
      char* ptr = storage_begin_ptr + offset_;
      return ptr;
    }

    template <typename T>
    uint32_t Append(T value) {
      static_assert(alignof(T) <= 8,
                    "Class must have at most 8 byte alignment");

      auto ptr = LocatePtr(SizeInBlock(value));
#if PERFETTO_DCHECK_IS_ON()
      ptr = AppendUnchecked(ptr, Placer<T>::size(value));
#endif
      ptr = Placer<T>::Append(ptr, std::move(value));
      num_elements_++;

      auto cur_offset = offset_;
      offset_ = static_cast<uint32_t>(base::AlignUp<8>(static_cast<uint32_t>(
          ptr - reinterpret_cast<char*>(storage_.get()))));
      return cur_offset;
    }

    template <typename T>
    T Evict(uint32_t offset) {
      PERFETTO_DCHECK(offset < size_);
      PERFETTO_DCHECK(offset % 8 == 0);

      char* ptr = reinterpret_cast<char*>(storage_.get()) + offset;
      T value = Placer<T>::Evict(ptr);
      num_elements_evicted_++;
      return value;
    }

    template <typename T>
    static size_t SizeInBlock(const T& value) {
#if PERFETTO_DCHECK_IS_ON()
      return Placer<T>::size(value) + sizeof(size_t);
#else
      return Placer<T>::size(value);
#endif
    }

    uint32_t offset() const { return offset_; }
    bool empty() const { return num_elements_ == num_elements_evicted_; }

   private:
    uint32_t size_;
    uint32_t offset_ = 0;

    uint32_t num_elements_ = 0;
    uint32_t num_elements_evicted_ = 0;

    base::AlignedUniquePtr<uint64_t> storage_;
  };

  template <typename T>
  class Placer {
   public:
    static char* Append(char* ptr, T value) {
      return AppendUnchecked(ptr, std::move(value));
    }
    static T Evict(char* ptr) {
#if PERFETTO_DCHECK_IS_ON()
      uint64_t size = EvictUnchecked<size_t>(&ptr);
      PERFETTO_DCHECK(size == sizeof(T));
#endif
      return EvictUnchecked<T>(&ptr);
    }
    static size_t size(const T&) { return sizeof(T); }
  };

  // Stores details of TrackEventData: presence of attributes and the
  // lenght of the array.
  struct TrackEventDataDescriptor {
   public:
    static constexpr uint64_t kBitsForNumber = 4;
    static constexpr uint64_t kMaxNumberValue = 1 << kBitsForNumber;
    static constexpr uint64_t kThreadTimestampMask =
        (1 << (kBitsForNumber + 1));
    static constexpr uint64_t kThreadInstructionCountMask =
        (1 << kBitsForNumber);

    TrackEventDataDescriptor(bool has_thread_timestamp,
                             bool has_thread_instruction_count,
                             uint64_t number_of_counter_values)
        : packed_value_((static_cast<uint64_t>(has_thread_timestamp
                                               << (kBitsForNumber + 1))) |
                        static_cast<uint64_t>(has_thread_instruction_count
                                              << kBitsForNumber) |
                        number_of_counter_values) {
      PERFETTO_DCHECK(kMaxNumberValue > number_of_counter_values);
    }

    explicit TrackEventDataDescriptor(const TrackEventData& ted)
        : TrackEventDataDescriptor(ted.thread_timestamp.has_value(),
                                   ted.thread_instruction_count.has_value(),
                                   0) {
      static_assert(kMaxNumberValue > TrackEventData::kMaxNumExtraCounters,
                    "kMaxNumExtraCounters can't be compressed properly");
      size_t num = 0;
      while (!std::equal_to<double>()(ted.extra_counter_values[num], 0) &&
             (num < ted.kMaxNumExtraCounters))
        num++;
      packed_value_ |= num;
    }

    bool HasThreadTimestamp() const {
      return static_cast<bool>(packed_value_ & kThreadTimestampMask);
    }

    bool HasThreadInstructionCount() const {
      return static_cast<bool>(packed_value_ & kThreadInstructionCountMask);
    }

    uint64_t NumberOfCounterValues() const {
      return static_cast<uint64_t>(
          packed_value_ & static_cast<uint64_t>(~(3 << kBitsForNumber)));
    }

    uint64_t TrackEventDataSize() const {
      return sizeof(TracePacketData) +
             8l * (HasThreadTimestamp() + HasThreadInstructionCount() +
                   /*counter_value*/ 1 + NumberOfCounterValues());
    }

   private:
    uint64_t packed_value_ = 0;
  };

  template <>
  class Placer<TrackEventData> {
   public:
    static char* Append(char* ptr, TrackEventData ted) {
      auto ted_desc = TrackEventDataDescriptor(ted);
      ptr = AppendUnchecked(ptr, ted_desc);
      ptr =
          AppendUnchecked(ptr, TracePacketData{std::move(ted.packet),
                                               std::move(ted.sequence_state)});
      ptr = AppendUnchecked(ptr, ted.counter_value);
      if (ted_desc.HasThreadTimestamp()) {
        ptr = AppendUnchecked(ptr, ted.thread_timestamp.value());
      }
      if (ted_desc.HasThreadInstructionCount()) {
        ptr = AppendUnchecked(ptr, ted.thread_instruction_count.value());
      }
      if (ted_desc.NumberOfCounterValues() > 0) {
        for (size_t i = 0; i < ted_desc.NumberOfCounterValues(); i++) {
          ptr = AppendUnchecked(ptr, ted.extra_counter_values[i]);
        }
      }
      return ptr;
    }

    static TrackEventData Evict(char* ptr) {
      size_t size = 0;
#if PERFETTO_DCHECK_IS_ON()
      size = EvictUnchecked<size_t>(&ptr);
#endif
      auto ted_desc = EvictUnchecked<TrackEventDataDescriptor>(&ptr);
      PERFETTO_DCHECK(size == (ted_desc.TrackEventDataSize() +
                               sizeof(TrackEventDataDescriptor)));
      TrackEventData ted(EvictUnchecked<TracePacketData>(&ptr));
      ted.counter_value = EvictUnchecked<double>(&ptr);
      if (ted_desc.HasThreadTimestamp()) {
        ted.thread_timestamp = EvictUnchecked<int64_t>(&ptr);
      }
      if (ted_desc.HasThreadInstructionCount()) {
        ted.thread_instruction_count = EvictUnchecked<int64_t>(&ptr);
      }
      if (ted_desc.NumberOfCounterValues() > 0) {
        for (size_t i = 0; i < ted_desc.NumberOfCounterValues(); i++) {
          ted.extra_counter_values[i] = EvictUnchecked<double>(&ptr);
        }
      }
      return ted;
    }
    static size_t size(const TrackEventData& value) {
      return TrackEventDataDescriptor(value).TrackEventDataSize() +
             sizeof(TrackEventDataDescriptor);
    }
  };

  explicit VariadicQueue(uint32_t block_size) : block_size_(block_size) {
    mem_blocks_.emplace_back(Block(block_size_));
  }

  uint32_t GlobalMemOffsetFromLastBlockOffset(uint32_t block_offset) const {
    return (deleted_blocks_ + static_cast<uint32_t>(mem_blocks_.size()) - 1) *
               block_size_ +
           block_offset;
  }

  Block& FetchAppendBlock(uint64_t size) {
    PERFETTO_DCHECK(!mem_blocks_.empty());

    if (PERFETTO_UNLIKELY(!mem_blocks_.back().HasSpace(size))) {
      mem_blocks_.emplace_back(Block(block_size_));
    }

    auto& back_block = mem_blocks_.back();
    PERFETTO_DCHECK(back_block.HasSpace(size));
    return back_block;
  }

  std::deque<Block> mem_blocks_;

  uint32_t block_size_ = kDefaultSize;
  uint32_t deleted_blocks_ = 0;
};

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACE_SORTER_QUEUE_H_
