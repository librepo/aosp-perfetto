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

#ifndef SRC_TRACE_PROCESSOR_TRACE_SORTER_QUEUE_H_
#define SRC_TRACE_PROCESSOR_TRACE_SORTER_QUEUE_H_

#include "src/trace_processor/timestamped_trace_piece.h"

namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {

class VariadicQueue {
 public:
  VariadicQueue() { mem_blocks_.emplace_back(); }
  bool empty() {
    return mem_blocks_.empty() ||
           (mem_blocks_.size() == 1 && mem_blocks_.front().empty());
  }

  template <typename T>
  uint64_t AppendMemBlock(T value) {
    PERFETTO_DCHECK(!mem_blocks_.empty());

    if (PERFETTO_UNLIKELY(!mem_blocks_.back().HasSpace<T>())) {
      mem_blocks_.emplace_back();
    }

    auto& back_block = mem_blocks_.back();
    PERFETTO_DCHECK(back_block.HasSpace<T>());
    return GlobalMemOffsetFromLastBlockOffset(
        back_block.Append(std::move(value)));
  }

  template <typename T>
  T EvictMemBlock(uint64_t global_offset) {
    uint64_t block = (global_offset / MemBlock::kSize) - deleted_blocks_;
    uint64_t block_offset = global_offset % MemBlock::kSize;
    return mem_blocks_[block].Evict<T>(block_offset);
  }

  uint64_t GlobalMemOffsetFromLastBlockOffset(uint64_t block_offset) const {
    return (deleted_blocks_ + mem_blocks_.size() - 1) * MemBlock::kSize +
           block_offset;
  }

  uint64_t CurrentMemBlockOffset() const {
    PERFETTO_DCHECK(!mem_blocks_.empty());
    return GlobalMemOffsetFromLastBlockOffset(mem_blocks_.back().offset());
  }

  void RemoveEmptyFront() {
    while (mem_blocks_.size() > 1 && mem_blocks_.front().empty()) {
      mem_blocks_.pop_front();
      deleted_blocks_++;
    }
  }

  struct MemBlockDescriptor {
   public:
    static constexpr uint8_t kTypeBits = 4;
    static constexpr uint64_t kTypeMask = (1 << kTypeBits) - 1;
    static constexpr uint64_t kOffsetShift = kTypeBits;
    static constexpr uint64_t kMaxType = kTypeMask;

    static_assert(static_cast<uint8_t>(TimestampedTracePiece::Type::kSize) <=
                      kTypeMask,
                  "Too many bits for type");

    MemBlockDescriptor(uint64_t offset, TimestampedTracePiece::Type type)
        : packed_value_((offset << kOffsetShift) |
                        static_cast<uint64_t>(type)) {}

    uint64_t offset() const { return packed_value_ >> kOffsetShift; }

    TimestampedTracePiece::Type type() const {
      return static_cast<TimestampedTracePiece::Type>(packed_value_ &
                                                      kTypeMask);
    }

   private:
    uint64_t packed_value_ = 0;
  };

 private:
  class MemBlock {
   public:
    static constexpr uint32_t kSize = 1 * 1024 * 1024;  // 1MB

    MemBlock()
        : storage_(
              base::AlignedAllocTyped<uint64_t>(kSize / sizeof(uint64_t))) {}

    template <typename T>
    bool HasSpace() const {
      return sizeof(T) <= kSize - offset_;
    }

    template <typename T>
    uint64_t Append(T value) {
      static_assert(alignof(T) <= 8,
                    "Class must have at most 8 byte alignment");

      PERFETTO_DCHECK(offset_ % 8 == 0);
      PERFETTO_DCHECK(HasSpace<T>());

      uint64_t cur_offset = offset_;
      char* ptr = reinterpret_cast<char*>(storage_.get()) + cur_offset;
      new (ptr) T(std::move(value));

      offset_ = RoundUpToPowerOf8(offset_ + sizeof(T));

      num_elements_++;
      return cur_offset;
    }

    template <typename T>
    T Evict(uint64_t offset) {
      PERFETTO_DCHECK(offset < kSize);
      PERFETTO_DCHECK(offset % 8 == 0);

      char* ptr = reinterpret_cast<char*>(storage_.get()) + offset;
      T* type_ptr = reinterpret_cast<T*>(ptr);
      T out(std::move(*type_ptr));
      if (!std::is_trivially_destructible<T>::value) {
        type_ptr->~T();
      }

      num_elements_evicted_++;
      return out;
    }

    uint64_t offset() const { return offset_; }
    bool empty() { return num_elements_ == num_elements_evicted_; }

   private:
    static inline uint64_t RoundUpToPowerOf8(uint64_t offset) {
      return (offset + 7) & (~0u << 3);
    }

    uint32_t num_elements_ = 0;
    uint32_t num_elements_evicted_ = 0;
    base::AlignedUniquePtr<uint64_t> storage_;
    uint64_t offset_ = 0;
  };

  std::deque<MemBlock> mem_blocks_;
  uint64_t deleted_blocks_ = 0;
};

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACE_SORTER_QUEUE_H_
