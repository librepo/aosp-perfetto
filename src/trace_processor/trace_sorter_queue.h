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

#include <cstdint>
#include "src/trace_processor/timestamped_trace_piece.h"

namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {

static constexpr uint32_t kSize = 1 * 1024 * 1024;  // 1MB

class VariadicQueue {
 public:
  VariadicQueue() : VariadicQueue(kSize) {}
  static VariadicQueue VariadicQueueForTesting(uint32_t size) {
    return VariadicQueue(size);
  }

  bool empty() {
    return mem_blocks_.empty() ||
           (mem_blocks_.size() == 1 && mem_blocks_.front().empty());
  }

  template <typename T>
  uint64_t AppendMemBlock(T value) {
    PERFETTO_DCHECK(!mem_blocks_.empty());

    if (PERFETTO_UNLIKELY(!mem_blocks_.back().HasSpace<T>())) {
      mem_blocks_.emplace_back(MemBlock(block_size_));
    }

    auto& back_block = mem_blocks_.back();
    PERFETTO_DCHECK(back_block.HasSpace<T>());
    return GlobalMemOffsetFromLastBlockOffset(
        back_block.Append(std::move(value)));
  }

  template <typename T>
  T EvictMemBlock(uint64_t global_offset) {
    uint64_t block = (global_offset / block_size_) - deleted_blocks_;
    uint64_t block_offset = global_offset % block_size_;
    return mem_blocks_[block].Evict<T>(block_offset);
  }

  uint64_t GlobalMemOffsetFromLastBlockOffset(uint64_t block_offset) const {
    return (deleted_blocks_ + mem_blocks_.size() - 1) * block_size_ +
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
  explicit VariadicQueue(uint32_t block_size) : block_size_(block_size) {
    mem_blocks_.emplace_back(MemBlock(block_size_));
  }
  class MemBlock {
   public:
    explicit MemBlock(uint32_t block_size)
        : size_(block_size),
          storage_(
              base::AlignedAllocTyped<uint64_t>(size_ / sizeof(uint64_t))) {}

    template <typename T>
    bool HasSpace() const {
#if PERFETTO_DCHECK_IS_ON()
      return sizeof(T) + sizeof(uint64_t) <= size_ - offset_;
#else
      return sizeof(T) <= size_ - offset_;
#endif
    }

    template <typename T>
    uint64_t Append(T value) {
      static_assert(alignof(T) <= 8,
                    "Class must have at most 8 byte alignment");

      PERFETTO_DCHECK(offset_ % 8 == 0);
      PERFETTO_DCHECK(HasSpace<T>());

      uint64_t cur_offset = offset_;
      char* storage_begin_ptr = reinterpret_cast<char*>(storage_.get());
      char* ptr = storage_begin_ptr + cur_offset;
#if PERFETTO_DCHECK_IS_ON()
      uint64_t* size_ptr = reinterpret_cast<uint64_t*>(ptr);
      *size_ptr = sizeof(T);
      ptr += sizeof(uint64_t);
#endif
      new (ptr) T(std::move(value));
      num_elements_++;
      ptr += sizeof(T);
      offset_ =
          RoundUpToPowerOf8(static_cast<uint32_t>(ptr - storage_begin_ptr));
      return cur_offset;
    }

    template <typename T>
    T Evict(uint64_t offset) {
      PERFETTO_DCHECK(offset < size_);
      PERFETTO_DCHECK(offset % 8 == 0);

      char* ptr = reinterpret_cast<char*>(storage_.get()) + offset;
#if PERFETTO_DCHECK_IS_ON()
      uint64_t size = *reinterpret_cast<uint64_t*>(ptr);
      ptr += sizeof(uint64_t);
      PERFETTO_DCHECK(size == sizeof(T));
#endif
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
    uint32_t size_;
    uint32_t num_elements_ = 0;
    uint32_t num_elements_evicted_ = 0;
    base::AlignedUniquePtr<uint64_t> storage_;
    uint64_t offset_ = 0;
  };

  const uint32_t block_size_ = kSize;
  std::deque<MemBlock> mem_blocks_;
  uint64_t deleted_blocks_ = 0;
};

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACE_SORTER_QUEUE_H_
