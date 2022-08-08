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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_V4L2_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_V4L2_TRACKER_H_

#include <stdint.h>
#include <cstdint>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/weak_ptr.h"

#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/trace/ftrace/v4l2.pbzero.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class V4l2Tracker : public Destructible {
 public:
  // Declared public for testing only.
  explicit V4l2Tracker(TraceProcessorContext*);
  V4l2Tracker(const V4l2Tracker&) = delete;
  V4l2Tracker& operator=(const V4l2Tracker&) = delete;
  ~V4l2Tracker() override;
  static V4l2Tracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->v4l2_tracker) {
      context->v4l2_tracker.reset(new V4l2Tracker(context));
    }
    return static_cast<V4l2Tracker*>(context->v4l2_tracker.get());
  }

  void ParseV4l2Event(uint64_t fld_id,
                      int64_t timestamp,
                      uint32_t pid,
                      protozero::ConstBytes);

 private:
  struct BufferEvent {
   public:
    int32_t minor;
    base::Optional<uint32_t> index;
    base::Optional<uint32_t> type;
    base::Optional<uint32_t> bytesused;
    uint32_t flags;
    uint32_t field;
    int64_t timestamp;
    uint32_t sequence;
    uint32_t timecode_flags;
    uint32_t timecode_frames;
    uint32_t timecode_hours;
    uint32_t timecode_minutes;
    uint32_t timecode_seconds;
    uint32_t timecode_type;
    uint32_t timecode_userbits0;
    uint32_t timecode_userbits1;
    uint32_t timecode_userbits2;
    uint32_t timecode_userbits3;
  };

  struct QueuedBuffer {
    base::Optional<SliceId> queue_slice_id;
  };

  base::Optional<SliceId> addSlice(base::StackString<64> buf_name,
                                   int64_t timestamp,
                                   uint32_t pid,
                                   const BufferEvent& evt);

  void addArgs(ArgsTracker::BoundInserter* inserter, const BufferEvent& evt);

  TraceProcessorContext* const context_;
  base::FlatHashMap<uint64_t, QueuedBuffer> queued_buffers_;

  const StringId v4l2_id_;
  const StringId v4l2_qbuf_id_;
  const StringId v4l2_dqbuf_id_;
  const StringId minor_id_;
  const StringId index_id_;
  const StringId type_id_;
  const StringId bytesused_id_;
  const StringId flags_id_;
  const StringId field_id_;
  const StringId timestamp_id_;
  const StringId timecode_type_id_;
  const StringId timecode_flags_id_;
  const StringId timecode_frames_id_;
  const StringId timecode_seconds_id_;
  const StringId timecode_minutes_id_;
  const StringId timecode_hours_id_;
  const StringId timecode_userbits0_id_;
  const StringId timecode_userbits1_id_;
  const StringId timecode_userbits2_id_;
  const StringId timecode_userbits3_id_;
  const StringId sequence_id_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_V4L2_TRACKER_H_
