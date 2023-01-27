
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
#ifndef SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_COMPRESSION_H_
#define SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_COMPRESSION_H_
#include <deque>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/small_vector.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/sorter/trace_sorter_descriptors.h"
namespace perfetto {
namespace trace_processor {
namespace trace_sorter_internal {

using BlobPtr = RefPtr<TraceBlob>;
using SequencePtr = RefPtr<PacketSequenceStateGeneration>;

// Pointers to TraceBlobs and PacketSequenceStateGeneration for one block.
class BlockStorageofTracePacketData {
 public:
  static constexpr uint8_t kMaxBlobVectorSize =
      1 << CompressionDescriptor::kBitsForBlobIndex;
  static constexpr uint8_t kMaxSequenceVectorSize =
      1 << CompressionDescriptor::kBitsForSequenceIndex;

  // Adds blob to the vector and returns the index.
  base::Optional<uint8_t> GetOrAddBlob(const BlobPtr& tb) {
    // It is the last blob in vector
    if (!blobs_.empty() && blobs_.back() == tb) {
      return static_cast<uint8_t>(blobs_.size() - 1);
    }

    // Blobs vector is full
    if (blobs_.size() >= decltype(blobs_)::kInlineSize) {
      return base::nullopt;
    }

    blobs_.emplace_back(tb);
    return static_cast<uint8_t>(blobs_.size() - 1);
  }

  // Adds sequence ptr to the vector and returns the index.
  base::Optional<uint8_t> GetOrAddSequence(const SequencePtr& seq) {
    auto it = std::find(seq_states_.begin(), seq_states_.end(), seq);
    if (it != seq_states_.end()) {
      return static_cast<uint8_t>(std::distance(seq_states_.begin(), it));
    }
    if (seq_states_.size() >= decltype(seq_states_)::kInlineSize) {
      return base::nullopt;
    }
    seq_states_.emplace_back(seq);
    return static_cast<uint8_t>(seq_states_.size() - 1);
  }

  base::SmallVector<BlobPtr, kMaxBlobVectorSize> blobs() const {
    return blobs_;
  }

  base::SmallVector<SequencePtr, kMaxSequenceVectorSize> seq_states() const {
    return seq_states_;
  }

 private:
  base::SmallVector<BlobPtr, kMaxBlobVectorSize> blobs_;
  base::SmallVector<SequencePtr, kMaxSequenceVectorSize> seq_states_;
};

// Responsible for inserting value into BlockWideStorage if viable.
class TraceBlobViewStorageInserter {
 public:
  explicit TraceBlobViewStorageInserter(BlockStorageofTracePacketData* storage)
      : block_wide_storage_(storage) {}

  template <typename T>
  void operator()(T&) {}

  void operator()(TraceBlobView& tbv) {
    PERFETTO_DCHECK(!blob_index_);
    PERFETTO_DCHECK(!trace_blob_view_);
    PERFETTO_DCHECK(tbv);
    // PERFETTO_ELOG("TBV: %u %u", tbv.offset(), tbv.length());
    blob_index_ = block_wide_storage_->GetOrAddBlob(tbv.blob());
    if (blob_index_) {
      trace_blob_view_ = std::move(tbv);
    }
  }

  void operator()(SequencePtr& seq_state) {
    PERFETTO_DCHECK(!seq_index_);
    seq_index_ = block_wide_storage_->GetOrAddSequence(seq_state);
    if (seq_index_) {
      seq_state_ = std::move(seq_state);
    }
  }

  base::Optional<uint8_t> blob_index() const { return blob_index_; }
  const TraceBlobView& trace_blob_view() const { return trace_blob_view_; }
  base::Optional<uint8_t> seq_index() const { return seq_index_; }

 private:
  BlockStorageofTracePacketData* block_wide_storage_ = nullptr;
  base::Optional<uint8_t> blob_index_;
  TraceBlobView trace_blob_view_;
  base::Optional<uint8_t> seq_index_;
  SequencePtr seq_state_;
};

class Sizer {
 public:
  template <typename T>
  void operator()(T&) {
    size_ += sizeof(T);
  }
  uint32_t size() const { return size_; }

 private:
  uint32_t size_ = 0;
};

// TODO(mayzner): needs some class documentation.
class MemoryWriter {
 public:
  explicit MemoryWriter(char* ptr, bool skip_blob, bool skip_seq_state)
      : ptr_(ptr), skip_blob_(skip_blob), skip_seq_state_(skip_seq_state) {}

  template <typename T>
  void operator()(T& value) {
    ForceWrite(std::move(value));
  }

  void operator()(TraceBlobView& value) {
    if (!skip_blob_) {
      ForceWrite(std::move(value));
    }
    skip_blob_ = false;
  }

  void operator()(SequencePtr& value) {
    if (!skip_seq_state_) {
      ForceWrite(std::move(value));
    }
    skip_seq_state_ = false;
  }

  void writeCompressionDescriptor(CompressionDescriptor desc) {
    ForceWrite(desc);
  }

  char* ptr() const { return ptr_; }

 private:
  template <typename T>
  void ForceWrite(T value) {
    PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(ptr_) % alignof(T) == 0);
    new (ptr_) T(std::move(value));
    ptr_ += sizeof(T);
  }

 private:
  char* ptr_ = nullptr;
  bool skip_blob_ = false;
  bool skip_seq_state_ = false;
};

// TODO(mayzner): needs some class documentation.
class MemoryEvicter {
 public:
  explicit MemoryEvicter(char* ptr) : ptr_(ptr) {}

  template <typename T>
  void operator()(T& value) {
    value = ForceEvict<T>();
  }

  void operator()(TraceBlobView& value) {
    value = trace_blob_view_ ? std::move(*trace_blob_view_)
                             : ForceEvict<TraceBlobView>();
  }

  void operator()(SequencePtr& value) {
    value = seq_state_ ? std::move(seq_state_) : ForceEvict<SequencePtr>();
  }

  CompressionDescriptor fetchCompressionDescriptor() {
    return ForceEvict<CompressionDescriptor>();
  }

  void set_trace_blob_view(TraceBlobView tbv) {
    trace_blob_view_ = std::move(tbv);
  }
  void set_seq_state(SequencePtr seq_state) {
    seq_state_ = std::move(seq_state);
  }

 private:
  template <typename T>
  T ForceEvict() {
    PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(ptr_) % alignof(T) == 0);
    T* type_ptr = reinterpret_cast<T*>(ptr_);
    T value(std::move(*type_ptr));
    type_ptr->~T();
    ptr_ += sizeof(T);
    return value;
  }

 private:
  char* ptr_ = nullptr;
  base::Optional<TraceBlobView> trace_blob_view_;
  SequencePtr seq_state_;
};

// TODO(mayzner): this and below needs to be renamed to something better. Also
// This should probs be converted into the class to avoid computing
// TrackEventDataDescriptor many times.
template <typename T, typename Callback>
void Run(Callback& callback, T& value) {
  callback(value);
}

template <typename Callback>
void Run(Callback& callback, TracePacketData& tpd) {
  Run(callback, tpd.packet);
  Run(callback, tpd.sequence_state);
}

template <typename Callback>
void Run(Callback& callback, TrackEventData& ted) {
  TrackEventDataDescriptor ted_desc(ted);
  Run(callback, ted_desc);
  Run(callback, ted.trace_packet_data);
  if (ted_desc.HasThreadTimestamp()) {
    ted.thread_timestamp = ted.thread_timestamp.value_or(0);
    Run(callback, ted.thread_timestamp.value());
  }
  if (ted_desc.HasThreadInstructionCount()) {
    ted.thread_instruction_count = ted.thread_instruction_count.value_or(0);
    Run(callback, ted.thread_instruction_count.value());
  }
  Run(callback, ted.counter_value);
  for (uint32_t i = 0; i < ted_desc.NumberOfCounterValues(); i++) {
    Run(callback, ted.extra_counter_values[i]);
  }
}

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_COMPRESSION_H_
