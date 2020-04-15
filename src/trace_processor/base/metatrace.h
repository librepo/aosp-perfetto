/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_BASE_METATRACE_H_
#define SRC_TRACE_PROCESSOR_BASE_METATRACE_H_

#include <array>
#include <vector>

#include "src/trace_processor/base/metatrace_events.h"

#include "perfetto/base/time.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/message.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/protozero/scattered_stream_writer.h"

#include "protos/perfetto/trace/perfetto/trace_processor_metatrace.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace metatrace {

// Stores whether meta-tracing is enabled.
extern bool g_enabled;

inline uint64_t TraceTimeNowNs() {
  return static_cast<uint64_t>(base::GetBootTimeNs().count());
}

template <size_t slice_bytes>
class StackAndHeapBuffer : public protozero::ScatteredStreamWriter::Delegate {
 public:
  StackAndHeapBuffer() : heap_buffer_(slice_bytes, slice_bytes) {}
  ~StackAndHeapBuffer() override = default;

  // protozero::ScatteredStreamWriter::Delegate implementation.
  protozero::ContiguousMemoryRange GetNewBuffer() override {
    AdjustUsedSizeOfCurrentSlice();
    if (!used_stack_) {
      used_stack_ = true;
      return protozero::ContiguousMemoryRange{&stack_buffer_[0],
                                              &stack_buffer_[slice_bytes]};
    }
    used_heap_ = true;
    return heap_buffer_.GetNewBuffer();
  }

  std::vector<uint8_t> StitchSlices() {
    AdjustUsedSizeOfCurrentSlice();
    std::vector<uint8_t> buffer = heap_buffer_.StitchSlices();
    if (used_stack_) {
      buffer.insert(buffer.begin(), &stack_buffer_[0],
                    &stack_buffer_[slice_bytes - stack_bytes_available_]);
    }
    return buffer;
  }

  void set_writer(protozero::ScatteredStreamWriter* writer) {
    writer_ = writer;
    heap_buffer_.set_writer(writer);
  }

  void Reset() {
    if (!used_stack_)
      return;
    used_stack_ = false;
    used_heap_ = false;
    stack_bytes_available_ = slice_bytes;
    heap_buffer_.Reset();
  }

  void AdjustUsedSizeOfCurrentSlice() {
    if (used_stack_ && !used_heap_) {
      stack_bytes_available_ = writer_->bytes_available();
    }
  }

 private:
  protozero::ScatteredStreamWriter* writer_ = nullptr;
  protozero::ScatteredHeapBuffer heap_buffer_;

  bool used_stack_ = false;
  bool used_heap_ = false;
  size_t stack_bytes_available_ = slice_bytes;
  uint8_t stack_buffer_[slice_bytes];
};

// Helper function to create stack and (if necessary) heap-based protozero
// messages in one line.
template <size_t slice_bytes, typename T = ::protozero::Message>
class StackAndHeapBuffered {
 public:
  StackAndHeapBuffered() : shb_(), writer_(&shb_) {
    shb_.set_writer(&writer_);
    msg_.Reset(&writer_);
  }

  // This can't be neither copied nor moved because Message hands out pointers
  // to itself when creating submessages.
  StackAndHeapBuffered(const StackAndHeapBuffered&) = delete;
  StackAndHeapBuffered& operator=(const StackAndHeapBuffered&) = delete;
  StackAndHeapBuffered(StackAndHeapBuffered&&) = delete;
  StackAndHeapBuffered& operator=(StackAndHeapBuffered&&) = delete;

  T* get() { return &msg_; }
  T* operator->() { return &msg_; }

  std::vector<uint8_t> SerializeAsArray() {
    msg_.Finalize();
    return shb_.StitchSlices();
  }

  void Reset() {
    shb_.Reset();
    writer_.Reset(protozero::ContiguousMemoryRange{});
    msg_.Reset(&writer_);
  }

 private:
  StackAndHeapBuffer<slice_bytes> shb_;
  protozero::ScatteredStreamWriter writer_;
  T msg_;
};

using Context = protos::pbzero::TraceProcessorMetatrace;

struct Record {
  // Timestamp since boot in ns.
  uint64_t timestamp_ns;

  // Duration of the event.
  uint32_t duration_ns;

  // The id of the event stored in the record.
  EventId event_id;

  // Indicates whether this record is currently already
  // held.
  uint64_t generation = 0;

  // Extra context for some types of events.
  StackAndHeapBuffered<1024, Context> context;
};

// Implementation of fixed-size ring buffer. The implementation of this
// class is modelled on the RingBuffer in metatrace.h of base but is different
// in a couple of ways:
//  1. This class is *not* thread safe.
//  2. The Record type stored in this class has the capability of storing
//     extra, event-specific context. For example, when tracing SQL query
//     execution, we store the query string.
//  3. The buffer is designed to be written continuously while meta-tracing
//     is enabled and read one-shot at the end of execution.
class RingBuffer {
 public:
  static constexpr uint32_t kCapacity = 256 * 1024;

  // This iterator is not idempotent and will bump the read index in the buffer
  // at the end of the reads. There can be only one reader at any time.
  // Usage: for (auto it = RingBuffer::GetReadIterator(); it; ++it) { it->... }
  class ReadIterator {
   public:
    ReadIterator(ReadIterator&& other) {
      PERFETTO_DCHECK(other.buffer_);
      buffer_ = other.buffer_;
      cur_ = other.cur_;
      end_ = other.end_;
      other.buffer_ = nullptr;
    }

    ~ReadIterator() {
      if (!buffer_)
        return;
      buffer_->is_reading_ = false;
    }

    explicit operator bool() const { return cur_ < end_; }
    Record* operator->() { return buffer_->At(cur_); }
    Record& operator*() { return *operator->(); }

    // This is for ++it. it++ is deliberately not supported.
    ReadIterator& operator++() {
      PERFETTO_DCHECK(cur_ < end_);
      ++cur_;
      return *this;
    }

   private:
    friend class RingBuffer;
    ReadIterator(RingBuffer* buffer, uint64_t end)
        : buffer_(buffer),
          cur_(end / kCapacity == 0 ? 0 : end + 1 - kCapacity),
          end_(end) {}
    ReadIterator& operator=(const ReadIterator&) = delete;
    ReadIterator(const ReadIterator&) = delete;

    RingBuffer* buffer_ = nullptr;
    uint64_t cur_ = 0;
    uint64_t end_ = 0;
  };

  RingBuffer();
  ~RingBuffer() = default;

  Record* AppendRecord(EventId event_id) {
    PERFETTO_DCHECK(!is_reading_);
    Record* record = At(write_idx_++);
    record->timestamp_ns = TraceTimeNowNs();
    record->event_id = event_id;
    record->generation++;
    return record;
  }

  Record* At(uint64_t idx) { return &data_[idx % kCapacity]; }

  ReadIterator GetReadIterator() {
    PERFETTO_DCHECK(!is_reading_);
    is_reading_ = true;
    return ReadIterator(this, write_idx_);
  }

  static RingBuffer* GetInstance() {
    static RingBuffer* rb = new RingBuffer();
    return rb;
  }

  uint64_t IndexOf(Record* record) {
    return static_cast<uint64_t>(std::distance(data_.data(), record));
  }

 private:
  uint64_t write_idx_ = 0;
  bool is_reading_ = false;

  std::array<Record, kCapacity> data_;
};

class ScopedEvent {
 public:
  ScopedEvent() = default;

  ~ScopedEvent() {
    if (PERFETTO_LIKELY(!record_))
      return;
    if (record_->generation != generation_)
      return;
    auto now = TraceTimeNowNs();
    record_->duration_ns = static_cast<uint32_t>(now - record_->timestamp_ns);
  }

  ScopedEvent(ScopedEvent&& value) {
    record_ = value.record_;
    generation_ = value.generation_;
    value.record_ = nullptr;
  }

  template <typename Fn = void(Context*)>
  static ScopedEvent Create(
      EventId event_id,
      Fn context_fn = [](Context*) {}) {
    if (PERFETTO_LIKELY(!g_enabled))
      return ScopedEvent();

    ScopedEvent event;
    event.record_ = RingBuffer::GetInstance()->AppendRecord(event_id);
    event.generation_ = event.record_->generation;
    event.record_->context.Reset();
    context_fn(event.record_->context.get());
    return event;
  }

 private:
  ScopedEvent(const ScopedEvent&) = delete;
  ScopedEvent& operator=(const ScopedEvent&) = delete;

  ScopedEvent& operator=(ScopedEvent&& value) = delete;

  Record* record_ = nullptr;
  uint64_t generation_ = 0;
};

// Enables meta-tracing of trace-processor.
void Enable();

// Disables meta-tracing of trace-processor.
void Disable();

// Returns an iterator to read the metatrace records from the ring-buffer.
inline RingBuffer::ReadIterator ReadRecords() {
  return RingBuffer::GetInstance()->GetReadIterator();
}

// Boilerplate to derive a unique variable name for the event.
#define PERFETTO_TP_METATRACE_UID2(a, b) a##b
#define PERFETTO_TP_METATRACE_UID(x) PERFETTO_TP_METATRACE_UID2(metatrace_, x)

#define PERFETTO_TP_TRACE(event_id)             \
  auto PERFETTO_TP_METATRACE_UID(__COUNTER__) = \
      ::perfetto::trace_processor::metatrace::ScopedEvent::Create(event_id)

#define PERFETTO_TP_TRACE_CTX(event_id, context_fn)                         \
  auto PERFETTO_TP_METATRACE_UID(__COUNTER__) =                             \
      ::perfetto::trace_processor::metatrace::ScopedEvent::Create(event_id, \
                                                                  context_fn)

}  // namespace metatrace
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_BASE_METATRACE_H_
