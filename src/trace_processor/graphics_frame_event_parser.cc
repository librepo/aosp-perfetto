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

#include "src/trace_processor/graphics_frame_event_parser.h"

#include "perfetto/protozero/field.h"
#include "perfetto/trace/android/graphics_frame_event.pbzero.h"
#include "src/trace_processor/args_tracker.h"
#include "src/trace_processor/slice_tracker.h"
#include "src/trace_processor/trace_processor_context.h"
#include "src/trace_processor/virtual_track_tracker.h"

namespace perfetto {
namespace trace_processor {

using BufferEventType = protos::pbzero::GraphicsFrameEvent_BufferEventType;

GraphicsFrameEventParser::GraphicsFrameEventParser(
    TraceProcessorContext* context)
    : context_(context),
      graphics_event_scope_id_(
          context->storage->InternString("graphics_frame_event.scope")),
      unspecified_event_name_id_(
          context->storage->InternString("frame.buffer.unspecified_event")),
      dequeue_name_id_(context->storage->InternString("frame.buffer.dequeue")),
      queue_name_id_(context->storage->InternString("frame.buffer.queue")),
      post_name_id_(context->storage->InternString("frame.buffer.post")),
      acquire_name_id_(context->storage->InternString("frame.buffer.acquire")),
      latch_name_id_(context->storage->InternString("frame.buffer.latch")),
      hwc_composition_queued_name_id_(context->storage->InternString(
          "frame.buffer.hwc_composition_queued")),
      fallback_composition_name_id_(
          context->storage->InternString("frame.buffer.fallback_composition")),
      present_name_id_(context->storage->InternString("frame.buffer.present")),
      release_name_id_(context->storage->InternString("frame.buffer.release")),
      modify_name_id_(context->storage->InternString("frame.buffer.modify")),
      unknown_event_name_id_(context->storage->InternString("unknown_event")),
      no_layer_name_name_id_(context->storage->InternString("no_layer_name")),
      layer_name_key_id_(context->storage->InternString("layer_name")),
      frame_number_key_id_(context->storage->InternString("frame_number")),
      event_type_name_ids_(
          {{BufferEventType::GraphicsFrameEvent_BufferEventType_UNSPECIFIED,
            unspecified_event_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_DEQUEUE,
            dequeue_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_QUEUE,
            queue_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_POST,
            post_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_ACQUIRE_FENCE,
            acquire_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_LATCH,
            latch_name_id_},
           {BufferEventType::
                GraphicsFrameEvent_BufferEventType_HWC_COMPOSITION_QUEUED,
            hwc_composition_queued_name_id_},
           {BufferEventType::
                GraphicsFrameEvent_BufferEventType_FALLBACK_COMPOSITION,
            fallback_composition_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_PRESENT_FENCE,
            present_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_RELEASE_FENCE,
            release_name_id_},
           {BufferEventType::GraphicsFrameEvent_BufferEventType_MODIFY,
            modify_name_id_}}) {}

void GraphicsFrameEventParser::ParseEvent(int64_t timestamp, ConstBytes blob) {
  protos::pbzero::GraphicsFrameEvent_Decoder frame_event(blob.data, blob.size);
  if (!frame_event.has_buffer_event()) {
    return;
  }

  ConstBytes bufferBlob = frame_event.buffer_event();
  protos::pbzero::GraphicsFrameEvent_BufferEvent_Decoder event(bufferBlob.data,
                                                               bufferBlob.size);

  if (!event.has_buffer_id()) {
    return;
  }

  StringId event_name_id = unknown_event_name_id_;
  if (event.has_type()) {
    auto type = event.type();
    for (auto& type_id : event_type_name_ids_) {
      if (type_id.first == type) {
        event_name_id = type_id.second;
        break;
      }
    }
  }

  const uint32_t buffer_id = event.buffer_id();
  StringId layer_name_id;
  std::string track_name;
  if (event.has_layer_name()) {
    const std::string layer_name = event.layer_name().ToStdString();
    layer_name_id =
        context_->storage->InternString(base::StringView(layer_name));
    track_name = layer_name + "_buffer_" + std::to_string(buffer_id);
  } else {
    layer_name_id = no_layer_name_name_id_;
    track_name = "unknown_layer_buffer_" + std::to_string(buffer_id);
  }

  const StringId track_name_id =
      context_->storage->InternString(base::StringView(track_name));
  const int64_t duration =
      event.has_duration_ns() ? static_cast<int64_t>(event.duration_ns()) : 0;
  const uint32_t frame_number =
      event.has_frame_number() ? event.frame_number() : 0;

  const TrackId track_id = context_->virtual_track_tracker->GetOrCreateTrack(
      {VirtualTrackScope::kGlobal, 0 /* upid */, buffer_id,
       graphics_event_scope_id_},
      track_name_id);

  context_->slice_tracker->Scoped(
      timestamp, track_id, RefType::kRefTrack, 0 /* cat */, event_name_id,
      duration,
      [this, layer_name_id, frame_number](ArgsTracker* args_tracker,
                                          RowId row_id) {
        args_tracker->AddArg(row_id, frame_number_key_id_, frame_number_key_id_,
                             Variadic::UnsignedInteger(frame_number));
        args_tracker->AddArg(row_id, layer_name_key_id_, layer_name_key_id_,
                             Variadic::String(layer_name_id));
      });
}

}  // namespace trace_processor
}  // namespace perfetto
