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

#ifndef SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_QUEUE_H_
#define SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_QUEUE_H_

#include <cstddef>
#include <deque>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/small_vector.h"
#include "perfetto/ext/base/utils.h"
#include "src/trace_processor/sorter/trace_sorter_compression.h"

namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {

// 1MB is good tradeoff between having big enough memory blocks so that we don't
// need to often append and remove blocks for big traces, but small enough to
// not overuse memory for small traces.
static constexpr uint32_t kDefaultSize = 1 * 1024 * 1024;  // 1MB

// Used for storing the data for all different packet data types.
class VariadicQueue {
 public:
  // Returned by |Append| and should be passed to |Evict| to extract the
  // stored state from the queue.
  struct InsertedObjectReference {
    uint32_t offset;
    bool blob_compressed;
    bool seq_compressed;
  };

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
  InsertedObjectReference Append(T value) {
    PERFETTO_DCHECK(!mem_blocks_.empty());

    Sizer sizer;
    Run(sizer, value);
    uint32_t size = sizer.size();

    if (PERFETTO_UNLIKELY(!mem_blocks_.back().HasSpace(size))) {
      mem_blocks_.emplace_back(Block(block_size_));
    }
    auto& back_block = mem_blocks_.back();
    PERFETTO_DCHECK(back_block.HasSpace(size));
    return GlobalRefFromLastBlockRef(back_block.Append(std::move(value)));
  }

  // Moves object out of queue storage.
  template <typename T>
  T Evict(InsertedObjectReference ref) {
    uint32_t block = (ref.offset / block_size_) - deleted_blocks_;
    uint32_t block_offset = ref.offset % block_size_;
    return mem_blocks_[block].Evict<T>(block_offset, ref.blob_compressed,
                                       ref.seq_compressed);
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

    bool HasSpace(uint64_t size) const { return size <= size_ - offset_; }

    template <typename T>
    InsertedObjectReference Append(T value) {
      static_assert(alignof(T) <= 8,
                    "Class must have at most 8 byte alignment");
      PERFETTO_DCHECK(offset_ % 8 == 0);

      TraceBlobViewStorageInserter inserter(&tbv_storage_);
      Run(inserter, value);

      base::Optional<uint8_t> blob_index = inserter.blob_index();
      base::Optional<uint8_t> seq_index = inserter.seq_index();

      char* storage_begin_ptr = reinterpret_cast<char*>(storage_.get());

      MemoryWriter writer(storage_begin_ptr + offset_, blob_index.has_value(),
                          seq_index.has_value());
      if (blob_index || seq_index) {
        const TraceBlobView& tbv = inserter.trace_blob_view();
        uint32_t offset = tbv ? tbv.offset() : 0;
        uint32_t length = tbv ? tbv.length() : 0;
        writer.ForceWrite(CompressionDescriptor(
            blob_index.value_or(0), seq_index.value_or(0), offset, length));
      }
      Run(writer, value);

      auto cur_offset = offset_;
      offset_ = static_cast<uint32_t>(base::AlignUp<8>(
          static_cast<uint32_t>(writer.ptr() - storage_begin_ptr)));
      num_elements_++;
      return InsertedObjectReference{cur_offset, blob_index.has_value(),
                                     seq_index.has_value()};
    }

    template <typename T>
    T Evict(uint32_t offset, bool blob_compressed, bool seq_compressed) {
      PERFETTO_DCHECK(offset < size_);
      PERFETTO_DCHECK(offset % 8 == 0);

      Evicter evicter(reinterpret_cast<char*>(storage_.get()) + offset);
      if (blob_compressed || seq_compressed) {
        auto descriptor = evicter.ForceEvict<CompressionDescriptor>();
        if (blob_compressed) {
          evicter.set_trace_blob_view(
              TraceBlobView(tbv_storage_.blobs()[descriptor.blob_index()],
                            descriptor.offset(), descriptor.length()));
        }
        if (seq_compressed) {
          evicter.set_seq_state(
              tbv_storage_.seq_states()[descriptor.seq_index()]);
        }
      }
      T value;
      Run(evicter, value);
      num_elements_evicted_++;
      return value;
    }

    uint32_t offset() const { return offset_; }
    bool empty() const { return num_elements_ == num_elements_evicted_; }

   private:
    uint32_t size_;
    uint32_t offset_ = 0;

    uint32_t num_elements_ = 0;
    uint32_t num_elements_evicted_ = 0;

    base::AlignedUniquePtr<uint64_t> storage_;
    TraceBlobViewBlowideStorage tbv_storage_;
  };

  explicit VariadicQueue(uint32_t block_size) : block_size_(block_size) {
    mem_blocks_.emplace_back(Block(block_size_));
  }

  uint32_t GlobalMemOffsetFromLastBlockOffset(uint32_t block_offset) const {
    return (deleted_blocks_ + static_cast<uint32_t>(mem_blocks_.size()) - 1) *
               block_size_ +
           block_offset;
  }

  InsertedObjectReference GlobalRefFromLastBlockRef(
      InsertedObjectReference ref) const {
    uint32_t global_offset = GlobalMemOffsetFromLastBlockOffset(ref.offset);
    return InsertedObjectReference{global_offset, ref.blob_compressed,
                                   ref.seq_compressed};
  }

  std::deque<Block> mem_blocks_;

  uint32_t block_size_ = kDefaultSize;
  uint32_t deleted_blocks_ = 0;
};

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_QUEUE_H_
