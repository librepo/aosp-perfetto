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

#ifndef SRC_TRACE_PROCESSOR_TRACE_SORTER_H_
#define SRC_TRACE_PROCESSOR_TRACE_SORTER_H_

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "perfetto/ext/base/circular_queue.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/trace_parser.h"
#include "src/trace_processor/timestamped_trace_piece.h"

namespace perfetto {
namespace trace_processor {

class PacketSequenceState;
struct SystraceLine;

// This class takes care of sorting events parsed from the trace stream in
// arbitrary order and pushing them to the next pipeline stages (parsing) in
// order. In order to support streaming use-cases, sorting happens within a
// window.
//
// Events are held in the TraceSorter staging area (events_) until either:
// 1. We can determine that it's safe to extract events by observing
//  TracingServiceEvent Flush and ReadBuffer events
// 2. The trace EOF is reached
//
// Incremental extraction
//
// Incremental extraction happens by using a combination of flush and read
// buffer events from the tracing service. Note that incremental extraction
// is only applicable for write_into_file traces; ring-buffer traces will
// be sorted fully in-memory implicitly because there is only a single read
// buffer call at the end.
//
// The algorithm for incremental extraction is explained in detail at
// go/trace-sorting-is-complicated.
//
// Sorting algorithm
//
// The sorting algorithm is designed around the assumption that:
// - Most events come from ftrace.
// - Ftrace events are sorted within each cpu most of the times.
//
// Due to this, this class is oprerates as a streaming merge-sort of N+1 queues
// (N = num cpus + 1 for non-ftrace events). Each queue in turn gets sorted (if
// necessary) before proceeding with the global merge-sort-extract.
//
// When an event is pushed through, it is just appended to the end of one of
// the N queues. While appending, we keep track of the fact that the queue
// is still ordered or just lost ordering. When an out-of-order event is
// detected on a queue we keep track of: (1) the offset within the queue where
// the chaos begun, (2) the timestamp that broke the ordering.
//
// When we decide to extract events from the queues into the next stages of
// the trace processor, we re-sort the events in the queue. Rather than
// re-sorting everything all the times, we use the above knowledge to restrict
// sorting to the (hopefully smaller) tail of the |events_| staging area.
// At any time, the first partition of |events_| [0 .. sort_start_idx_) is
// ordered, and the second partition [sort_start_idx_.. end] is not.
// We use a logarithmic bound search operation to figure out what is the index
// within the first partition where sorting should start, and sort all events
// from there to the end.
class TraceSorter {
 public:
  enum class SortingMode {
    kDefault,
    kFullSort,
  };

  TraceSorter(TraceProcessorContext* context,
              std::unique_ptr<TraceParser> parser,
              SortingMode);

  inline void PushTracePacket(int64_t timestamp,
                              PacketSequenceState* state,
                              TraceBlobView event) {
    uint64_t offset = AppendMemBlock(
        TracePacketData{std::move(event), state->current_generation()});
    AppendNonFtraceEvent(
        {timestamp, MemBlockDescriptor(offset, Type::kJsonValue)});
  }

  inline void PushJsonValue(int64_t timestamp, std::string json_value) {
    uint64_t offset = AppendMemBlock(std::move(json_value));
    AppendNonFtraceEvent(
        {timestamp, MemBlockDescriptor(offset, Type::kJsonValue)});
  }

  inline void PushFuchsiaRecord(int64_t timestamp,
                                std::unique_ptr<FuchsiaRecord> fuchsia_record) {
    uint64_t offset = AppendMemBlock(std::move(fuchsia_record));
    AppendNonFtraceEvent(
        {timestamp, MemBlockDescriptor(offset, Type::kFuchsiaRecord)});
  }

  inline void PushSystraceLine(std::unique_ptr<SystraceLine> systrace_line) {
    auto ts = systrace_line->ts;
    uint64_t offset = AppendMemBlock(std::move(systrace_line));
    AppendNonFtraceEvent({ts, MemBlockDescriptor(offset, Type::kSystraceLine)});
  }

  inline void PushTrackEventPacket(
      int64_t timestamp,
      std::unique_ptr<TrackEventData> track_event) {
    uint64_t offset = AppendMemBlock(std::move(track_event));
    AppendNonFtraceEvent(
        {timestamp, MemBlockDescriptor(offset, Type::kTrackEvent)});
  }

  inline void PushFtraceEvent(uint32_t cpu,
                              int64_t timestamp,
                              TraceBlobView event,
                              PacketSequenceState* state) {
    auto* queue = GetQueue(cpu + 1);
    uint64_t offset = AppendMemBlock(
        FtraceEventData{std::move(event), state->current_generation()});
    queue->Append(TimestampedDescriptor{
        timestamp, MemBlockDescriptor(offset, Type::kFtraceEvent)});
    UpdateGlobalTs(queue);
  }
  inline void PushInlineFtraceEvent(uint32_t cpu,
                                    int64_t timestamp,
                                    InlineSchedSwitch inline_sched_switch) {
    // TODO(rsavitski): if a trace has a mix of normal & "compact" events (being
    // pushed through this function), the ftrace batches will no longer be fully
    // sorted by timestamp. In such situations, we will have to sort at the end
    // of the batch. We can do better as both sub-sequences are sorted however.
    // Consider adding extra queues, or pushing them in a merge-sort fashion
    // // instead.
    auto* queue = GetQueue(cpu + 1);
    uint64_t offset = AppendMemBlock(inline_sched_switch);
    queue->Append(TimestampedDescriptor{
        timestamp, MemBlockDescriptor(offset, Type::kInlineSchedSwitch)});
    UpdateGlobalTs(queue);
  }
  inline void PushInlineFtraceEvent(uint32_t cpu,
                                    int64_t timestamp,
                                    InlineSchedWaking inline_sched_waking) {
    auto* queue = GetQueue(cpu + 1);

    uint64_t offset = AppendMemBlock(inline_sched_waking);
    queue->Append(TimestampedDescriptor{
        timestamp,
        MemBlockDescriptor(offset,
                           TimestampedTracePiece::Type::kInlineSchedWaking)});
    UpdateGlobalTs(queue);
  }

  void ExtractEventsForced() {
    uint64_t cur_mem_block_offset = CurrentMemBlockOffset();
    SortAndExtractEventsUntilPacket(cur_mem_block_offset);
    queues_.resize(0);

    mem_block_offset_for_extraction_ = cur_mem_block_offset;
    flushes_since_extraction_ = 0;
  }

  void NotifyFlushEvent() { flushes_since_extraction_++; }

  void NotifyReadBufferEvent() {
    if (sorting_mode_ == SortingMode::kFullSort ||
        flushes_since_extraction_ < 2) {
      return;
    }

    SortAndExtractEventsUntilPacket(mem_block_offset_for_extraction_);
    mem_block_offset_for_extraction_ = CurrentMemBlockOffset();
    flushes_since_extraction_ = 0;
  }

  int64_t max_timestamp() const { return global_max_ts_; }

 private:
  using Type = TimestampedTracePiece::Type;
  static constexpr uint32_t kNoBatch = std::numeric_limits<uint32_t>::max();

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
  struct TimestampedDescriptor {
    int64_t ts;
    MemBlockDescriptor descriptor;

    // For std::lower_bound().
    static inline bool Compare(const TimestampedDescriptor& x, int64_t ts) {
      return x.ts < ts;
    }

    // For std::sort().
    inline bool operator<(const TimestampedDescriptor& desc) const {
      return ts < desc.ts ||
             (ts == desc.ts && descriptor.offset() < desc.descriptor.offset());
    }

    // For std::sort(). Without this the compiler will fall back on invoking
    // move operators on temporary objects.
    friend void swap(TimestampedDescriptor& a, TimestampedDescriptor& b) {
      // We know that TimestampedTracePiece is 64-byte aligned (because of the
      // alignas(64) in the declaration above). We also know that swapping it is
      // trivial and we can just swap the memory without invoking move
      // operators. The cast to aligned_storage below allows the compiler to
      // turn this into a bunch of movaps with large XMM registers (128/256/512
      // bit depending on -mavx).
      using AS =
          typename std::aligned_storage<sizeof(TimestampedDescriptor),
                                        alignof(TimestampedDescriptor)>::type;
      using std::swap;
      swap(reinterpret_cast<AS&>(a), reinterpret_cast<AS&>(b));
    }
  };

  struct MemBlock {
   public:
    static constexpr uint32_t kSize = 1 * 1024 * 1024;  // 1MB

    MemBlock() : storage_(base::PagedMemory::Allocate(kSize)) {}

    template <typename T>
    bool HasSpace() const {
      return sizeof(T) <= storage_.size() - offset_;
    }

    template <typename T>
    uint64_t Append(T value) {
      static_assert(alignof(T) <= 8,
                    "Class must have at most 8 byte alignment");

      PERFETTO_DCHECK(offset_ % 8 == 0);
      PERFETTO_DCHECK(HasSpace<T>());

      uint64_t cur_offset = offset_;
      char* ptr = static_cast<char*>(storage_.Get()) + cur_offset;
      new (ptr) T(std::move(value));

      offset_ = RoundUpToPowerOf8(offset_ + sizeof(T));
      storage_.EnsureCommitted(offset_);

      num_elements_++;
      return cur_offset;
    }

    template <typename T>
    T MoveOut(uint64_t offset) {
      PERFETTO_DCHECK(offset < kSize);
      PERFETTO_DCHECK(offset % 8 == 0);

      char* ptr = static_cast<char*>(storage_.Get()) + offset;
      T* type_ptr = reinterpret_cast<T*>(ptr);
      T out(std::move(*type_ptr));
      if (!std::is_trivially_destructible<T>::value) {
        type_ptr->~T();
      }

      num_elements_moved_++;
      return out;
    }

    uint64_t offset() const { return offset_; }

    bool empty() { return num_elements_ == num_elements_moved_; }

   private:
    static inline uint64_t RoundUpToPowerOf8(uint64_t offset) {
      return (offset + 7) & (~0u << 3);
    }

    uint32_t num_elements_ = 0;
    uint32_t num_elements_moved_ = 0;
    base::PagedMemory storage_;
    uint64_t offset_ = 0;
  };

  struct Queue {
    inline void Append(TimestampedDescriptor ts_desc) {
      const int64_t ts = ts_desc.ts;
      events_.emplace_back(std::move(ts_desc));
      min_ts_ = std::min(min_ts_, ts);

      // Events are often seen in order.
      if (PERFETTO_LIKELY(ts >= max_ts_)) {
        max_ts_ = ts;
      } else {
        // The event is breaking ordering. The first time it happens, keep
        // track of which index we are at. We know that everything before that
        // is sorted (because events were pushed monotonically). Everything
        // after that index, instead, will need a sorting pass before moving
        // events to the next pipeline stage.
        if (sort_start_idx_ == 0) {
          PERFETTO_DCHECK(events_.size() >= 2);
          sort_start_idx_ = events_.size() - 1;
          sort_min_ts_ = ts;
        } else {
          sort_min_ts_ = std::min(sort_min_ts_, ts);
        }
      }

      PERFETTO_DCHECK(min_ts_ <= max_ts_);
    }

    bool needs_sorting() const { return sort_start_idx_ != 0; }
    void Sort();

    base::CircularQueue<TimestampedDescriptor> events_;
    int64_t min_ts_ = std::numeric_limits<int64_t>::max();
    int64_t max_ts_ = 0;
    size_t sort_start_idx_ = 0;
    int64_t sort_min_ts_ = std::numeric_limits<int64_t>::max();
  };

  template <typename T>
  uint64_t AppendMemBlock(T value) {
    PERFETTO_DCHECK(!mem_blocks_.empty());

    if (PERFETTO_UNLIKELY(!mem_blocks_.back().HasSpace<T>())) {
      mem_blocks_.emplace_back();
    }

    auto& back = mem_blocks_.back();
    PERFETTO_DCHECK(back.HasSpace<T>());
    return GlobalMemOffsetFromLastBlockOffset(back.Append(std::move(value)));
  }

  template <typename T>
  T MoveMemBlock(uint64_t global_offset) {
    uint64_t block = (global_offset / MemBlock::kSize) - deleted_blocks_;
    uint64_t block_offset = global_offset % MemBlock::kSize;
    return mem_blocks_[block].MoveOut<T>(block_offset);
  }

  uint64_t CurrentMemBlockOffset() const {
    PERFETTO_DCHECK(!mem_blocks_.empty());
    return GlobalMemOffsetFromLastBlockOffset(mem_blocks_.back().offset());
  }

  void SortAndExtractEventsUntilPacket(uint64_t limit_packet_idx);

  inline Queue* GetQueue(size_t index) {
    if (PERFETTO_UNLIKELY(index >= queues_.size()))
      queues_.resize(index + 1);
    return &queues_[index];
  }

  inline void AppendNonFtraceEvent(TimestampedDescriptor ts_desc) {
    Queue* queue = GetQueue(0);
    queue->Append(std::move(ts_desc));
    UpdateGlobalTs(queue);
  }

  inline void UpdateGlobalTs(Queue* queue) {
    global_min_ts_ = std::min(global_min_ts_, queue->min_ts_);
    global_max_ts_ = std::max(global_max_ts_, queue->max_ts_);
  }

  uint64_t GlobalMemOffsetFromLastBlockOffset(uint64_t block_offset) const {
    return (deleted_blocks_ + mem_blocks_.size() - 1) * MemBlock::kSize +
           block_offset;
  }

  template <typename T>
  void ParseTracePacket(size_t queue_idx,
                        const TimestampedDescriptor& ts_desc) {
    if (queue_idx == 0) {
      // queues_[0] is for non-ftrace packets.
      parser_->ParseTracePacket(
          ts_desc.ts,
          TimestampedTracePiece(ts_desc.ts,
                                MoveMemBlock<T>(ts_desc.descriptor.offset())));
    } else {
      // Ftrace queues start at offset 1. So queues_[1] = cpu[0] and so on.
      uint32_t cpu = static_cast<uint32_t>(queue_idx - 1);
      parser_->ParseFtracePacket(
          cpu, ts_desc.ts,
          TimestampedTracePiece(ts_desc.ts,
                                MoveMemBlock<T>(ts_desc.descriptor.offset())));
    }
  }

  void MaybePushEvent(size_t queue_idx, const TimestampedDescriptor& ts_desc)
      PERFETTO_ALWAYS_INLINE;

  TraceProcessorContext* context_;
  std::unique_ptr<TraceParser> parser_;

  // Whether we should ignore incremental extraction and just wait for
  // forced extractionn at the end of the trace.
  SortingMode sorting_mode_ = SortingMode::kDefault;

  // The packet offset until which events should be extracted. Set based
  // on the packet offset in |OnReadBuffer|.
  uint64_t mem_block_offset_for_extraction_ = 0;

  // The number of flushes which have happened since the last incremental
  // extraction.
  uint32_t flushes_since_extraction_ = 0;

  std::deque<MemBlock> mem_blocks_;
  uint64_t deleted_blocks_ = 0;

  // queues_[0] is the general (non-ftrace) queue.
  // queues_[1] is the ftrace queue for CPU(0).
  // queues_[x] is the ftrace queue for CPU(x - 1).
  std::vector<Queue> queues_;

  // max(e.timestamp for e in queues_).
  int64_t global_max_ts_ = 0;

  // min(e.timestamp for e in queues_).
  int64_t global_min_ts_ = std::numeric_limits<int64_t>::max();

  // Used for performance tests. True when setting
  // TRACE_PROCESSOR_SORT_ONLY=1.
  bool bypass_next_stage_for_testing_ = false;

  // max(e.ts for e pushed to next stage)
  int64_t latest_pushed_event_ts_ = std::numeric_limits<int64_t>::min();
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACE_SORTER_H_
