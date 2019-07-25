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

namespace perfetto {
namespace trace_processor {

GraphicsFrameEventParser::GraphicsFrameEventParser(TraceProcessorContext* context)
    : context_(context),
      post_name_id_(context->storage->InternString("frame.buffer.post")),
      acquire_name_id_(context->storage->InternString("frame.buffer.acquire")),
      latch_name_id_(context->storage->InternString("frame.buffer.latch")),
      hwc_composition_queued_name_id_(context->storage->InternString(
          "frame.buffer.hwc_composition_queued")),
      fallback_composition_name_id_(
          context->storage->InternString("frame.buffer.fallback_composition")),
      present_name_id_(context->storage->InternString("frame.buffer.present")),
      release_name_id_(context->storage->InternString("frame.buffer.release")),
      unknown_event_name_id_(context->storage->InternString("unknown_event")),
      no_layer_name_name_id_(context->storage->InternString("no_layer_name")),
      layer_name_key_id_(context->storage->InternString("layer_name")),
      frame_number_key_id_(context->storage->InternString("frame_number")) {}

using GraphicsFrameEvent = protos::pbzero::GraphicsFrameEvent;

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
    switch (event.type()) {
      case GraphicsFrameEvent::POST:
        event_name_id = post_name_id_;
        break;
      case GraphicsFrameEvent::ACQUIRE_FENCE:
        event_name_id = acquire_name_id_;
        break;
      case GraphicsFrameEvent::LATCH:
        event_name_id = latch_name_id_;
        break;
      case GraphicsFrameEvent::HWC_COMPOSITION_QUEUED:
        event_name_id = hwc_composition_queued_name_id_;
        break;
      case GraphicsFrameEvent::FALLBACK_COMPOSITION:
        event_name_id = fallback_composition_name_id_;
        break;
      case GraphicsFrameEvent::PRESENT_FENCE:
        event_name_id = present_name_id_;
        break;
      case GraphicsFrameEvent::RELEASE_FENCE:
        event_name_id = release_name_id_;
        break;
    }
  }

  StringId layer_name_id = no_layer_name_name_id_;
  if (event.has_layer_name()) {
    const std::string layer_name = event.layer_name().ToStdString();
    if (layer_name_ids_.find(layer_name) == layer_name_ids_.end()) {
      layer_name_ids_.emplace(layer_name, context_->storage->InternString(
                                              base::StringView(layer_name)));
    }
    layer_name_id = layer_name_ids_[layer_name];
  }

  const uint32_t buffer_id = event.buffer_id();
  const int64_t duration =
      event.has_duration_ns() ? static_cast<int64_t>(event.duration_ns()) : 0;
  const uint32_t frame_number =
      event.has_frame_number() ? event.frame_number() : 0;

  context_->slice_tracker->Scoped(
      timestamp, buffer_id, RefType::kRefTrack, 0 /* cat */, event_name_id,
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
