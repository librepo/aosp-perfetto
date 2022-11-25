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

// TODO(mayzner): needs some class documentation.
class BlockWideStorage {
 public:
  static constexpr uint8_t kMaxBlobVectorSize =
      1 << CompressionDescriptor::kBitsForBlobIndex;
  static constexpr uint8_t kMaxSequenceVectorSize =
      1 << CompressionDescriptor::kBitsForSequenceIndex;

  using BlobPtr = RefPtr<TraceBlob>;
  using SequencePtr = RefPtr<PacketSequenceStateGeneration>;

  base::Optional<uint8_t> GetOrAddBlob(const RefPtr<TraceBlob>& tb) {
    if (!blobs_.empty() && blobs_.back() == tb) {
      return static_cast<uint8_t>(blobs_.size() - 1);
    }
    if (blobs_.size() >= decltype(blobs_)::kInlineSize) {
      return base::nullopt;
    }
    blobs_.emplace_back(tb);
    return static_cast<uint8_t>(blobs_.size() - 1);
  }

  base::Optional<uint8_t> GetOrAddSequence(
      const RefPtr<PacketSequenceStateGeneration>& seq) {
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
class BlockWideStorageExtractor {
 public:
  explicit BlockWideStorageExtractor(BlockWideStorage* storage)
      : block_wide_storage_(storage) {}

  template <typename T>
  void operator()(T&) {}

  void operator()(TraceBlobView& tbv) {
    PERFETTO_DCHECK(!blob_index_);
    PERFETTO_DCHECK(!trace_blob_view_);
    blob_index_ = block_wide_storage_->GetOrAddBlob(tbv.blob());
    if (blob_index_) {
      trace_blob_view_ = std::move(tbv);
    }
  }
  void operator()(RefPtr<PacketSequenceStateGeneration>& seq_state) {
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
  BlockWideStorage* block_wide_storage_ = nullptr;

  base::Optional<uint8_t> blob_index_;
  TraceBlobView trace_blob_view_;

  base::Optional<uint8_t> seq_index_;
  RefPtr<PacketSequenceStateGeneration> seq_state_;
};

// TODO(mayzner): needs some class documentation.
class Writer {
 public:
  explicit Writer(char* ptr, bool skip_blob, bool skip_seq_state)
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
  void operator()(RefPtr<PacketSequenceStateGeneration>& value) {
    if (!skip_seq_state_) {
      ForceWrite(std::move(value));
    }
    skip_seq_state_ = false;
  }

  template <typename T>
  void ForceWrite(T value) {
    PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(ptr_) % alignof(T) == 0);
    new (ptr_) T(std::move(value));
    ptr_ += sizeof(T);
  }

  char* ptr() const { return ptr_; }

 private:
  char* ptr_ = nullptr;
  bool skip_blob_ = false;
  bool skip_seq_state_ = false;
};

// TODO(mayzner): needs some class documentation.
class Evicter {
 public:
  explicit Evicter(char* ptr) : ptr_(ptr) {}

  template <typename T>
  void operator()(T& value) {
    value = ForceEvict<T>();
  }
  void operator()(TraceBlobView& value) {
    value = trace_blob_view_ ? std::move(trace_blob_view_)
                             : ForceEvict<TraceBlobView>();
  }
  void operator()(RefPtr<PacketSequenceStateGeneration>& value) {
    value = seq_state_ ? std::move(seq_state_)
                       : ForceEvict<RefPtr<PacketSequenceStateGeneration>>();
  }

  template <typename T>
  T ForceEvict() {
    PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(ptr_) % alignof(T) == 0);
    T* type_ptr = reinterpret_cast<T*>(ptr_);
    T value(std::move(*type_ptr));
    type_ptr->~T();
    ptr_ += sizeof(T);
    return value;
  }

  void set_trace_blob_view(TraceBlobView tbv) {
    trace_blob_view_ = std::move(tbv);
  }
  void set_seq_state(RefPtr<PacketSequenceStateGeneration> seq_state) {
    seq_state_ = std::move(seq_state);
  }

 private:
  char* ptr_ = nullptr;
  TraceBlobView trace_blob_view_;
  RefPtr<PacketSequenceStateGeneration> seq_state_;
};

// TODO(mayzner): this and below needs to be renamed to something better. Also
// This should probs be converted into the class to avoid computing
// TrackEventDataDescriptor many times.
template <typename T, typename Callback>
void Handle(T& value, Callback& callback) {
  callback(value);
}

template <typename Callback>
void Handle(TracePacketData& tpd, Callback& callback) {
  Handle(tpd.packet, callback);
  Handle(tpd.sequence_state, callback);
}

template <typename Callback>
void Handle(TrackEventData& ted, Callback& callback) {
  TrackEventDataDescriptor ted_desc(ted);
  Handle(ted_desc, callback);
  Handle(ted.trace_packet_data, callback);

  if (ted_desc.HasThreadTimestamp()) {
    ted.thread_timestamp = ted.thread_timestamp.value_or(0);
    Handle(ted.thread_timestamp.value(), callback);
  }
  if (ted_desc.HasThreadInstructionCount()) {
    ted.thread_instruction_count = ted.thread_instruction_count.value_or(0);
    Handle(ted.thread_instruction_count.value(), callback);
  }

  Handle(ted.counter_value, callback);
  for (uint32_t i = 0; i < ted_desc.NumberOfCounterValues(); i++) {
    Handle(ted.extra_counter_values[i], callback);
  }
}

}  // namespace trace_sorter_internal
}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_SORTER_TRACE_SORTER_COMPRESSION_H_
