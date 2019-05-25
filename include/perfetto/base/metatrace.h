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

#ifndef INCLUDE_PERFETTO_BASE_METATRACE_H_
#define INCLUDE_PERFETTO_BASE_METATRACE_H_

#include <array>
#include <atomic>
#include <functional>
#include <string>

#include "perfetto/base/logging.h"
#include "perfetto/base/thread_utils.h"
#include "perfetto/base/time.h"
#include "perfetto/base/utils.h"

// A facility to trace execution of the perfetto codebase itself.
// The meta-tracing framework is organized into two layers:
//
// 1. A static ring-buffer in base/ (this file) that supports concurrent writes
//    and a single reader.
//    The responsibility of this layer is to store events and counters as
//    efficiently as possible without re-entering any tracing code.
//    This is really a static-storage-based ring-buffer based on a POJO array.
//    This layer does NOT deal with serializing the meta-trace buffer.
//    It post a task when it's half full and expects something outside of
//    base/ to drain the ring-buffer and serialize it, eventually writing it
//    into the trace itself.
//
// 2. A class in tracing/core which takes care of serializing the meta-trace
//    buffer into the trace itself. See metatrace_writer.h .
//
// This split is to allow the meta-tracing framework to be used from any part of
// the codebase.
namespace perfetto {

namespace base {
class TaskRunner;
}  // namespace base

namespace metatrace {

// Whether meta-tracing is enabled/disabled.
extern std::atomic<bool> g_enabled;

// Enables meta-tracing. |read_task| is a closure that will be called onto
// |task_runner| when the meta-tracing ring buffer is half full. The task is
// expected to read the ring buffer using RingBuffer::GetReadIterator() and
// serialize the contents onto a file or into the trace itself.
// |task_runner| must have static lifetime.
// Must be called on the |task_runner| passed.
void Enable(std::function<void()> read_task, base::TaskRunner* task_runner);

// Disables meta-tracing.
// Must be called on the same |task_runner| of Enable().
void Disable();

inline uint64_t TraceTimeNowNs() {
  return static_cast<uint64_t>(base::GetBootTimeNs().count());
}

// Holds the data for a metatrace event or counter.
struct Record {
  static constexpr uint16_t kTypeMask = 0x8000;
  static constexpr uint16_t kTypeCounter = 0x8000;
  static constexpr uint16_t kTypeEvent = 0;

  // This field is used also as a linearization barrier. It is always written at
  // end, after having filled all the other fields, so the read can determine
  // whether it can safely process the event.
  std::atomic<uint16_t> type_and_id;
  uint16_t thread_id;
  union {
    uint32_t duration_ns;   // If type == event.
    int32_t counter_value;  // If type == counter.
  };
  uint64_t timestamp_ns;
};

// This class uses static storage (as opposite to being a singleton) to:
// - Have the guarantee of always valid storage, so that meta-tracing can be
//   safely used in any part of the codebase, including base/ itself.
// - Avoid barriers that thread-safe static locals would require.
class RingBuffer {
 public:
  // This iterator is not idempotent and will bump the read index in the buffer
  // at the end of the reads. There can be only one reader at any time.
  // The iterator must live on the same thread that calls Enable()/Disable().
  class ReadIterator {
   public:
    ReadIterator(ReadIterator&& other) {
      PERFETTO_DCHECK(other.valid_);
      cur_ = other.cur_;
      end_ = other.end_;
      valid_ = true;
      other.valid_ = false;
    }

    ~ReadIterator() {
      if (!valid_)
        return;
      PERFETTO_DCHECK(cur_ >= RingBuffer::rd_index_);
      PERFETTO_DCHECK(cur_ <= RingBuffer::wr_index_);
      RingBuffer::rd_index_.store(cur_, std::memory_order_release);
    }

    explicit operator bool() const { return cur_ < end_; }
    const Record* operator->() const { return RingBuffer::At(cur_); }
    ReadIterator& operator++() {
      PERFETTO_DCHECK(cur_ < end_);
      // The memory_order_relaxed below is enough because:
      // - The reader is single-threaded and can't possibly re-read the same
      //   record within the same cycle.
      // - Before starting a read batch, the reader has an acquire barrier on
      //   |rd_index_|.
      // - After terminating a read batch, the ~ReadIterator dtor updates the
      //   |rd_index_| with release semantics.
      // - Reader and writer are typically kCapacity/2 apart. So unless an
      //   overrun happens a writer won't reuse a newly released record any time
      //   soon. If an overrun happens, everything is busted regardless.
      At(cur_)->type_and_id.store(0, std::memory_order_relaxed);
      ++cur_;
      return *this;
    }

   private:
    friend class RingBuffer;
    ReadIterator(uint64_t begin, uint64_t end) : cur_(begin), end_(end) {}
    ReadIterator& operator=(const ReadIterator&) = delete;
    ReadIterator(const ReadIterator&) = delete;
    uint64_t cur_;
    uint64_t end_;
    bool valid_ = true;
  };

  static Record* At(uint64_t index) {
    // Doesn't really have to be pow2, but if not the compiler will emit
    // arithmetic operations to compute the modulo instead of a bitwise AND.
    static_assert(!(kCapacity & (kCapacity - 1)), "kCapacity must be pow2");
    PERFETTO_DCHECK(index >= rd_index_);
    PERFETTO_DCHECK(index <= wr_index_);
    return &records_[index % kCapacity];
  }

  static Record* Append() {
    Record* record = At(wr_index_++);  // operator++ has acq-release semantics.
    // The reader is supposed to clear |type_and_id| after reading records.
    PERFETTO_DCHECK(record->type_and_id == 0);
    auto size = GetSize(std::memory_order_relaxed);
    if (PERFETTO_UNLIKELY(size > kCapacity / 2)) {
      if (!read_task_queued_)
        EnqueueReadTask();
      if (size >= kCapacity)
        has_overruns_.store(true, std::memory_order_relaxed);
    }
    return record;
  }

  // Can be called only on the same task runner passed to Initialize().
  static ReadIterator GetReadIterator() {
    PERFETTO_DCHECK(RingBuffer::IsOnValidTaskRunner());
    return ReadIterator(rd_index_.load(std::memory_order_acquire),
                        wr_index_.load(std::memory_order_acquire));
  }

  static void Reset();

  static bool has_overruns() {
    return has_overruns_.load(std::memory_order_relaxed);
  }

 private:
  friend class ReadIterator;
  static void EnqueueReadTask();

  static uint64_t GetSize(std::memory_order ord) {
    auto wr_index = wr_index_.load(ord);
    auto rd_index = rd_index_.load(ord);
    PERFETTO_DCHECK(wr_index >= rd_index);
    return wr_index - rd_index;
  }

  static bool IsOnValidTaskRunner();

  static constexpr size_t kCapacity = 4096;  // 4096 * 16 bytes = 64K.
  static std::array<Record, kCapacity> records_;
  static std::atomic<bool> read_task_queued_;
  static std::atomic<uint64_t> wr_index_;
  static std::atomic<uint64_t> rd_index_;
  static std::atomic<bool> has_overruns_;
};

inline void TraceCounter(uint16_t id, int32_t value) {
  // memory_order_relaxed is okay because the storage has static lifetime.
  if (PERFETTO_LIKELY(!g_enabled.load(std::memory_order_relaxed)))
    return;
  Record* record = RingBuffer::Append();
  record->thread_id = static_cast<uint16_t>(base::GetThreadId());
  record->timestamp_ns = TraceTimeNowNs();
  record->counter_value = value;
  record->type_and_id.store(Record::kTypeCounter | id,
                            std::memory_order_release);
}

class ScopedEvent {
 public:
  ScopedEvent(uint16_t id) {
    if (PERFETTO_LIKELY(!g_enabled.load(std::memory_order_relaxed)))
      return;
    id_ = id;
    record_ = RingBuffer::Append();
    record_->thread_id = static_cast<uint16_t>(base::GetThreadId());
    record_->timestamp_ns = TraceTimeNowNs();
  }

  ~ScopedEvent() {
    if (PERFETTO_LIKELY(!record_))
      return;
    auto now = TraceTimeNowNs();
    record_->duration_ns = static_cast<uint32_t>(now - record_->timestamp_ns);
    record_->type_and_id.store(Record::kTypeEvent | id_,
                               std::memory_order_release);
  }

 private:
  Record* record_ = nullptr;
  uint16_t id_ = 0;
  ScopedEvent(const ScopedEvent&) = delete;
  ScopedEvent& operator=(const ScopedEvent&) = delete;
};

#define PERFETTO_METATRACE_UID2(a, b) a##b
#define PERFETTO_METATRACE_UID(x) PERFETTO_METATRACE_UID2(metatrace_, x)

#define PERFETTO_METATRACE_SCOPED(ID, ...) \
  ::perfetto::metatrace::ScopedEvent PERFETTO_METATRACE_UID(__LINE__)(ID)

#define PERFETTO_METATRACE_COUNTER(ID, VALUE) \
  ::perfetto::metatrace::TraceCounter(ID, static_cast<int32_t>(VALUE))

}  // namespace metatrace
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_BASE_METATRACE_H_
