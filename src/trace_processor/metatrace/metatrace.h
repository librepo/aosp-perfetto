/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_METATRACE_METATRACE_H_
#define SRC_TRACE_PROCESSOR_METATRACE_METATRACE_H_

#include <array>
#include <functional>
#include <vector>

#include "perfetto/base/time.h"
#include "perfetto/ext/base/metatrace_events.h"
#include "perfetto/ext/base/string_view.h"

namespace perfetto {
namespace trace_processor {
namespace metatrace {

// Stores whether meta-tracing is enabled.
extern bool g_enabled;

inline uint64_t TraceTimeNowNs() {
  return static_cast<uint64_t>(base::GetBootTimeNs().count());
}

struct Record {
  // Timestamp since boot in ns.
  uint64_t timestamp_ns;

  // Duration of the event.
  uint32_t duration_ns;

  // The id of the event stored in the record.
  uint32_t event_id;

  // Indicates whether this record is currently already
  // held.
  uint64_t generation = 0;

  // Extra context for some types of events.
  char* args_buffer = nullptr;
  uint16_t args_buffer_size = 0;

  // Adds an arg to the record.
  void AddArg(base::StringView key, base::StringView value) {
    size_t new_buffer_size = args_buffer_size + key.size() + value.size() + 2;
    args_buffer = static_cast<char*>(realloc(args_buffer, new_buffer_size));

    auto write_str = [](char* out, base::StringView str) {
      strncpy(out, str.data(), str.size());
      out[str.size()] = '\0';
    };
    write_str(&args_buffer[args_buffer_size], key);
    write_str(&args_buffer[args_buffer_size + key.size() + 1], value);

    args_buffer_size = static_cast<uint16_t>(new_buffer_size);
  }

  void AddArg(base::StringView key, const std::string& value) {
    AddArg(key, base::StringView(value));
  }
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

  RingBuffer();
  ~RingBuffer() = default;

  Record* AppendRecord(uint32_t event_id) {
    PERFETTO_DCHECK(!is_reading_);
    Record* record = At(write_idx_++);
    record->timestamp_ns = TraceTimeNowNs();
    record->duration_ns = 0;
    record->event_id = event_id;
    record->generation++;
    return record;
  }

  Record* At(uint64_t idx) { return &data_[idx % kCapacity]; }

  void ReadAll(std::function<void(Record*)>);

  static RingBuffer* GetInstance() {
    static RingBuffer* rb = new RingBuffer();
    return rb;
  }

  uint64_t IndexOf(Record* record) {
    return static_cast<uint64_t>(std::distance(data_.data(), record));
  }

 private:
  bool is_reading_ = false;
  uint64_t write_idx_ = 0;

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

  template <typename Fn = void(Record*)>
  static ScopedEvent Create(
      uint32_t event_id,
      Fn args_fn = [](Record*) {}) {
    if (PERFETTO_LIKELY(!g_enabled))
      return ScopedEvent();

    ScopedEvent event;
    event.record_ = RingBuffer::GetInstance()->AppendRecord(event_id);
    event.generation_ = event.record_->generation;
    args_fn(event.record_);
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

// Disables meta-tracing of trace-processor and reads all records.
void DisableAndReadBuffer(std::function<void(Record*)>);

// Boilerplate to derive a unique variable name for the event.
#define PERFETTO_TP_METATRACE_UID2(a, b) a##b
#define PERFETTO_TP_METATRACE_UID(x) PERFETTO_TP_METATRACE_UID2(metatrace_, x)

#define PERFETTO_TP_SCOPED(event_id)                               \
  auto PERFETTO_TP_METATRACE_UID(__COUNTER__) =                    \
      ::perfetto::trace_processor::metatrace::ScopedEvent::Create( \
          ::perfetto::metatrace::event_id)

#define PERFETTO_TP_SCOPED_ARGS(event_id, args_fn)                 \
  auto PERFETTO_TP_METATRACE_UID(__COUNTER__) =                    \
      ::perfetto::trace_processor::metatrace::ScopedEvent::Create( \
          ::perfetto::metatrace::event_id, args_fn)

}  // namespace metatrace
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_METATRACE_METATRACE_H_
