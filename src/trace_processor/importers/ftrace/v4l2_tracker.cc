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

#include <memory>

#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/ext/base/hash.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/importers/proto/async_track_set_tracker.h"
#include "src/trace_processor/importers/ftrace/v4l2_tracker.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/v4l2.pbzero.h"
#include "v4l2_tracker.h"

namespace perfetto {
namespace trace_processor {

namespace {
using protozero::ConstBytes;
using protos::pbzero::FtraceEvent;
using protos::pbzero::V4l2QbufFtraceEvent;
using protos::pbzero::V4l2DqbufFtraceEvent;
using protos::pbzero::Vb2V4l2QbufFtraceEvent;
using protos::pbzero::Vb2V4l2DqbufFtraceEvent;
using protos::pbzero::Vb2V4l2BufQueueFtraceEvent;
using protos::pbzero::Vb2V4l2BufDoneFtraceEvent;
}

/*
void V4l2Tracker::BufferTracker::End(TraceProcessorContext *context, 
                                     int64_t timestamp, uint32_t pid, 
                                     const BufferEvent &evt) {
  base::StackString<64> buf_name(
      "%s minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
      end_tag_, evt.minor, evt.sequence, *evt.type, *evt.index);
  StringId buf_name_id = context->storage
      ->InternString(buf_name.string_view());

  UniqueTid utid = context->process_tracker->GetOrCreateThread(pid);
  TrackId track_id = context->track_tracker->InternThreadTrack(utid);
  base::Optional<SliceId> slice_id = context->slice_tracker->Scoped(
      timestamp, track_id, strings_->v4l2_id_, buf_name_id, 0,
      [this, &evt](ArgsTracker::BoundInserter* inserter) {
        this->addArgs(inserter, evt);
      });

  if (evt.type && evt.index) {
  }
}
*/

V4l2Tracker::V4l2Tracker(TraceProcessorContext* context)
    : context_(context),
      v4l2_id_(context->storage->InternString("Video 4 Linux 2")),
      v4l2_qbuf_id_(context->storage->InternString("v4l2_qbuf")),
      v4l2_dqbuf_id_(context->storage->InternString("v4l2_dqbuf")),
      minor_id_(context->storage->InternString("minor")),
      index_id_(context->storage->InternString("index")),
      type_id_(context->storage->InternString("type")),
      bytesused_id_(context->storage->InternString("bytesused")),
      flags_id_(context->storage->InternString("flags")),
      field_id_(context->storage->InternString("field")),
      timestamp_id_(context->storage->InternString("timestamp")),
      timecode_type_id_(context->storage->InternString("timecode_type")),
      timecode_flags_id_(context->storage->InternString("timecode_flags")),
      timecode_frames_id_(context->storage->InternString("timecode_frames")),
      timecode_seconds_id_(context->storage->InternString("timecode_seconds")),
      timecode_minutes_id_(context->storage->InternString("timecode_minutes")),
      timecode_hours_id_(context->storage->InternString("timecode_hours")),
      timecode_userbits0_id_(context->storage->InternString("timecode_userbits0")),
      timecode_userbits1_id_(context->storage->InternString("timecode_userbits1")),
      timecode_userbits2_id_(context->storage->InternString("timecode_userbits2")),
      timecode_userbits3_id_(context->storage->InternString("timecode_userbits3")),
      sequence_id_(context->storage->InternString("sequence")) {}

V4l2Tracker::~V4l2Tracker() = default;

void V4l2Tracker::ParseV4l2Event(uint64_t fld_id, int64_t timestamp,
                                 uint32_t pid, protozero::ConstBytes blob) {
  switch (fld_id) {
      case FtraceEvent::kV4l2QbufFieldNumber: {
        V4l2QbufFtraceEvent::Decoder pb_evt(blob.data, blob.size);
        BufferEvent evt;
        evt.minor = pb_evt.minor();
        evt.index = pb_evt.index();
        evt.type = pb_evt.type();
        evt.bytesused = pb_evt.bytesused();
        evt.flags = pb_evt.flags();
        evt.field = pb_evt.field();
        evt.timestamp = pb_evt.timestamp();
        evt.sequence = pb_evt.sequence();
        evt.timecode_flags = pb_evt.timecode_flags();
        evt.timecode_frames = pb_evt.timecode_frames();
        evt.timecode_hours = pb_evt.timecode_hours();
        evt.timecode_minutes = pb_evt.timecode_minutes();
        evt.timecode_seconds = pb_evt.timecode_seconds();
        evt.timecode_type = pb_evt.timecode_type();
        evt.timecode_userbits0 = pb_evt.timecode_userbits0();
        evt.timecode_userbits1 = pb_evt.timecode_userbits1();
        evt.timecode_userbits2 = pb_evt.timecode_userbits2();
        evt.timecode_userbits3 = pb_evt.timecode_userbits3();

        base::StackString<64> buf_name(
            "VIDIOC_QBUF minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
            evt.minor, evt.sequence, *evt.type, *evt.index);

        base::Optional<SliceId> slice_id = addSlice(
            buf_name, timestamp, pid, evt);

        uint64_t hash = base::Hash::Combine(
            evt.minor, evt.sequence, *evt.type, *evt.index);

        QueuedBuffer queued_buffer;
        queued_buffer.queue_slice_id = slice_id;

        queued_buffers_.Insert(hash, std::move(queued_buffer));
        break;
      }
      case FtraceEvent::kV4l2DqbufFieldNumber: {
        V4l2DqbufFtraceEvent::Decoder pb_evt(blob.data, blob.size);
        BufferEvent evt;
        evt.minor = pb_evt.minor();
        evt.index = pb_evt.index();
        evt.type = pb_evt.type();
        evt.bytesused = pb_evt.bytesused();
        evt.flags = pb_evt.flags();
        evt.field = pb_evt.field();
        evt.timestamp = pb_evt.timestamp();
        evt.sequence = pb_evt.sequence();
        evt.timecode_flags = pb_evt.timecode_flags();
        evt.timecode_frames = pb_evt.timecode_frames();
        evt.timecode_hours = pb_evt.timecode_hours();
        evt.timecode_minutes = pb_evt.timecode_minutes();
        evt.timecode_seconds = pb_evt.timecode_seconds();
        evt.timecode_type = pb_evt.timecode_type();
        evt.timecode_userbits0 = pb_evt.timecode_userbits0();
        evt.timecode_userbits1 = pb_evt.timecode_userbits1();
        evt.timecode_userbits2 = pb_evt.timecode_userbits2();
        evt.timecode_userbits3 = pb_evt.timecode_userbits3();

        base::StackString<64> buf_name(
            "VIDIOC_DQBUF minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
            evt.minor, evt.sequence, *evt.type, *evt.index);

        base::Optional<SliceId> slice_id = addSlice(
            buf_name, timestamp, pid, evt);

        uint64_t hash = base::Hash::Combine(
            evt.minor, evt.sequence, *evt.type, *evt.index);

        const QueuedBuffer* queued_buffer = queued_buffers_.Find(hash);
        if (queued_buffer) {
          if (queued_buffer->queue_slice_id && slice_id) {
            context_->flow_tracker->InsertFlow(
                *queued_buffer->queue_slice_id, *slice_id);
          }

          queued_buffers_.Erase(hash);
        }

        break;
      }
      case FtraceEvent::kVb2V4l2BufQueueFieldNumber: {
        Vb2V4l2BufQueueFtraceEvent::Decoder pb_evt(blob.data, blob.size);
        BufferEvent evt;
        evt.minor = pb_evt.minor();
        evt.index = base::nullopt;
        evt.type = base::nullopt;
        evt.bytesused = base::nullopt;
        evt.flags = pb_evt.flags();
        evt.field = pb_evt.field();
        evt.timestamp = pb_evt.timestamp();
        evt.sequence = pb_evt.sequence();
        evt.timecode_flags = pb_evt.timecode_flags();
        evt.timecode_frames = pb_evt.timecode_frames();
        evt.timecode_hours = pb_evt.timecode_hours();
        evt.timecode_minutes = pb_evt.timecode_minutes();
        evt.timecode_seconds = pb_evt.timecode_seconds();
        evt.timecode_type = pb_evt.timecode_type();
        evt.timecode_userbits0 = pb_evt.timecode_userbits0();
        evt.timecode_userbits1 = pb_evt.timecode_userbits1();
        evt.timecode_userbits2 = pb_evt.timecode_userbits2();
        evt.timecode_userbits3 = pb_evt.timecode_userbits3();

        base::StackString<64> buf_name(
            "vb2_v4l2_buf_queue minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
            evt.minor, evt.sequence, *evt.type, *evt.index);

        addSlice(buf_name, timestamp, pid, evt);
        break;
      }
      case FtraceEvent::kVb2V4l2BufDoneFieldNumber: {
        Vb2V4l2BufDoneFtraceEvent::Decoder pb_evt(blob.data, blob.size);
        BufferEvent evt;
        evt.minor = pb_evt.minor();
        evt.index = base::nullopt;
        evt.type = base::nullopt;
        evt.bytesused = base::nullopt;
        evt.flags = pb_evt.flags();
        evt.field = pb_evt.field();
        evt.timestamp = pb_evt.timestamp();
        evt.sequence = pb_evt.sequence();
        evt.timecode_flags = pb_evt.timecode_flags();
        evt.timecode_frames = pb_evt.timecode_frames();
        evt.timecode_hours = pb_evt.timecode_hours();
        evt.timecode_minutes = pb_evt.timecode_minutes();
        evt.timecode_seconds = pb_evt.timecode_seconds();
        evt.timecode_type = pb_evt.timecode_type();
        evt.timecode_userbits0 = pb_evt.timecode_userbits0();
        evt.timecode_userbits1 = pb_evt.timecode_userbits1();
        evt.timecode_userbits2 = pb_evt.timecode_userbits2();
        evt.timecode_userbits3 = pb_evt.timecode_userbits3();

        base::StackString<64> buf_name(
            "vb2_v4l2_buf_done minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
            evt.minor, evt.sequence, *evt.type, *evt.index);

        addSlice(buf_name, timestamp, pid, evt);
        break;
      }
      case FtraceEvent::kVb2V4l2QbufFieldNumber: {
        Vb2V4l2QbufFtraceEvent::Decoder pb_evt(blob.data, blob.size);
        BufferEvent evt;
        evt.minor = pb_evt.minor();
        evt.index = base::nullopt;
        evt.type = base::nullopt;
        evt.bytesused = base::nullopt;
        evt.flags = pb_evt.flags();
        evt.field = pb_evt.field();
        evt.timestamp = pb_evt.timestamp();
        evt.sequence = pb_evt.sequence();
        evt.timecode_flags = pb_evt.timecode_flags();
        evt.timecode_frames = pb_evt.timecode_frames();
        evt.timecode_hours = pb_evt.timecode_hours();
        evt.timecode_minutes = pb_evt.timecode_minutes();
        evt.timecode_seconds = pb_evt.timecode_seconds();
        evt.timecode_type = pb_evt.timecode_type();
        evt.timecode_userbits0 = pb_evt.timecode_userbits0();
        evt.timecode_userbits1 = pb_evt.timecode_userbits1();
        evt.timecode_userbits2 = pb_evt.timecode_userbits2();
        evt.timecode_userbits3 = pb_evt.timecode_userbits3();

        base::StackString<64> buf_name(
            "vb2_v4l2_qbuf minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
            evt.minor, evt.sequence, *evt.type, *evt.index);

        addSlice(buf_name, timestamp, pid, evt);
        break;
      }
      case FtraceEvent::kVb2V4l2DqbufFieldNumber: {
        Vb2V4l2DqbufFtraceEvent::Decoder pb_evt(blob.data, blob.size);
        BufferEvent evt;
        evt.minor = pb_evt.minor();
        evt.index = base::nullopt;
        evt.type = base::nullopt;
        evt.bytesused = base::nullopt;
        evt.flags = pb_evt.flags();
        evt.field = pb_evt.field();
        evt.timestamp = pb_evt.timestamp();
        evt.sequence = pb_evt.sequence();
        evt.timecode_flags = pb_evt.timecode_flags();
        evt.timecode_frames = pb_evt.timecode_frames();
        evt.timecode_hours = pb_evt.timecode_hours();
        evt.timecode_minutes = pb_evt.timecode_minutes();
        evt.timecode_seconds = pb_evt.timecode_seconds();
        evt.timecode_type = pb_evt.timecode_type();
        evt.timecode_userbits0 = pb_evt.timecode_userbits0();
        evt.timecode_userbits1 = pb_evt.timecode_userbits1();
        evt.timecode_userbits2 = pb_evt.timecode_userbits2();
        evt.timecode_userbits3 = pb_evt.timecode_userbits3();

        base::StackString<64> buf_name(
            "vb2_v4l2_qbuf minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
            evt.minor, evt.sequence, *evt.type, *evt.index);

        addSlice(buf_name, timestamp, pid, evt);
        break;
      }
      default:
        break;
  }
}

base::Optional<SliceId> V4l2Tracker::addSlice(base::StackString<64> buf_name,
                                              int64_t timestamp, uint32_t pid,
                                              const BufferEvent &evt) {
  StringId buf_name_id = context_->storage->InternString(
      buf_name.string_view());

  UniqueTid utid = context_->process_tracker->GetOrCreateThread(pid);
  TrackId track_id = context_->track_tracker->InternThreadTrack(utid);

  base::Optional<SliceId> slice_id = context_->slice_tracker->Scoped(
      timestamp, track_id, v4l2_id_, buf_name_id, 0,
      [this, &evt](ArgsTracker::BoundInserter* inserter) {
        this->addArgs(inserter, evt);
      });

  return slice_id;
}

void V4l2Tracker::addArgs(ArgsTracker::BoundInserter *inserter,
                          const BufferEvent &evt) {
  inserter->AddArg(minor_id_, Variadic::Integer(evt.minor));

  if (evt.index)
    inserter->AddArg(index_id_, Variadic::Integer(*evt.index));
  if (evt.type)
    inserter->AddArg(type_id_, Variadic::Integer(*evt.type));
  if (evt.bytesused)
    inserter->AddArg(bytesused_id_, Variadic::Integer(*evt.bytesused));

  inserter->AddArg(flags_id_, Variadic::Integer(evt.flags));
  inserter->AddArg(field_id_, Variadic::Integer(evt.field));
  inserter->AddArg(timestamp_id_, Variadic::Integer(evt.timestamp));
  inserter->AddArg(timecode_type_id_, Variadic::Integer(evt.timecode_type));
  inserter->AddArg(timecode_flags_id_, Variadic::Integer(evt.timecode_flags));
  inserter->AddArg(timecode_frames_id_, Variadic::Integer(evt.timecode_frames));
  inserter->AddArg(timecode_seconds_id_, Variadic::Integer(evt.timecode_seconds));
  inserter->AddArg(timecode_minutes_id_, Variadic::Integer(evt.timecode_minutes));
  inserter->AddArg(timecode_hours_id_, Variadic::Integer(evt.timecode_hours));
  inserter->AddArg(timecode_userbits0_id_, Variadic::Integer(evt.timecode_userbits0));
  inserter->AddArg(timecode_userbits1_id_, Variadic::Integer(evt.timecode_userbits1));
  inserter->AddArg(timecode_userbits2_id_, Variadic::Integer(evt.timecode_userbits2));
  inserter->AddArg(timecode_userbits3_id_, Variadic::Integer(evt.timecode_userbits3));
  inserter->AddArg(sequence_id_, Variadic::Integer(evt.sequence));
}


/*
void V4l2Tracker::ParseV4l2Qbuf(int64_t timestamp, uint32_t pid, 
                                protozero::ConstBytes blob) {
  protos::pbzero::V4l2QbufFtraceEvent::Decoder evt(blob.data, blob.size);

  base::StackString<64> buf_name(
      "VIDIOC_QBUF minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
      evt.minor(), evt.sequence(), evt.type(), evt.index());
  StringId buf_name_id = context_->storage
      ->InternString(buf_name.string_view());

  UniqueTid utid = context_->process_tracker->GetOrCreateThread(pid);
  TrackId track_id = context_->track_tracker->InternThreadTrack(utid);
  base::Optional<SliceId> slice_id = context_->slice_tracker->Scoped(
      timestamp, track_id, v4l2_id_, buf_name_id, 0,
      [this, &evt](ArgsTracker::BoundInserter* inserter) {
      });

  uint64_t hash = base::Hash::Combine(
      evt.minor(), evt.sequence(), evt.type(), evt.index());

  QueuedBuffer queued_buffer;
  queued_buffer.queue_slice_id = slice_id;

  queued_buffers_.Insert(hash, std::move(queued_buffer));
}

void V4l2Tracker::ParseV4l2Dqbuf(int64_t timestamp, uint32_t pid, 
                                protozero::ConstBytes blob) {
  protos::pbzero::V4l2DqbufFtraceEvent::Decoder evt(blob.data, blob.size);
  (void) pid;
  (void) v4l2_dqbuf_id_;

  base::StackString<64> buf_name(
      "VIDIOC_DQBUF minor=%" PRIu32 " seq=%" PRIu32 " type=%" PRIu32 " index=%" PRIu32,
      evt.minor(), evt.sequence(), evt.type(), evt.index());
  StringId buf_name_id = context_->storage
      ->InternString(buf_name.string_view());

  UniqueTid utid = context_->process_tracker->GetOrCreateThread(pid);
  TrackId track_id = context_->track_tracker->InternThreadTrack(utid);
  base::Optional<SliceId> slice_id = context_->slice_tracker->Scoped(
      timestamp, track_id, v4l2_id_, buf_name_id, 0,
      [this, &evt](ArgsTracker::BoundInserter* inserter) {
        inserter->AddArg(minor_id_, Variadic::Integer(evt.minor()));
        inserter->AddArg(index_id_, Variadic::Integer(evt.index()));
        inserter->AddArg(type_id_, Variadic::Integer(evt.type()));
        inserter->AddArg(bytesused_id_, Variadic::Integer(evt.bytesused()));
        inserter->AddArg(flags_id_, Variadic::Integer(evt.flags()));
        inserter->AddArg(field_id_, Variadic::Integer(evt.field()));
        inserter->AddArg(timestamp_id_, Variadic::Integer(evt.timestamp()));
        inserter->AddArg(timecode_type_id_, Variadic::Integer(evt.timecode_type()));
        inserter->AddArg(timecode_flags_id_, Variadic::Integer(evt.timecode_flags()));
        inserter->AddArg(timecode_frames_id_, Variadic::Integer(evt.timecode_frames()));
        inserter->AddArg(timecode_seconds_id_, Variadic::Integer(evt.timecode_seconds()));
        inserter->AddArg(timecode_minutes_id_, Variadic::Integer(evt.timecode_minutes()));
        inserter->AddArg(timecode_hours_id_, Variadic::Integer(evt.timecode_hours()));
        inserter->AddArg(timecode_userbits0_id_, Variadic::Integer(evt.timecode_userbits0()));
        inserter->AddArg(timecode_userbits1_id_, Variadic::Integer(evt.timecode_userbits1()));
        inserter->AddArg(timecode_userbits2_id_, Variadic::Integer(evt.timecode_userbits2()));
        inserter->AddArg(timecode_userbits3_id_, Variadic::Integer(evt.timecode_userbits3()));
        inserter->AddArg(sequence_id_, Variadic::Integer(evt.sequence()));
      });

  uint64_t hash = base::Hash::Combine(
      evt.minor(), evt.sequence(), evt.type(), evt.index());

  const QueuedBuffer* queued_buffer = queued_buffers_.Find(hash);
  if (queued_buffer) {
    if (queued_buffer->queue_slice_id && slice_id) {
      context_->flow_tracker->InsertFlow(
          *queued_buffer->queue_slice_id, *slice_id);
    }

    queued_buffers_.Erase(hash);
  }
}
*/

}
}
