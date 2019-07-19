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

#include "src/trace_processor/frame_event_parser.h"

#include "perfetto/protozero/field.h"
#include "perfetto/trace/android/frame_event.pbzero.h"
#include "src/trace_processor/args_tracker.h"
#include "src/trace_processor/slice_tracker.h"
#include "src/trace_processor/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

FrameEventParser::FrameEventParser(TraceProcessorContext* context)
    : context_(context),
      acquire_buffer_id_(
        context->storage->InternString("frame.buffer.acquire")),
      latch_buffer_id_(
          context->storage->InternString("frame.buffer.latch")),
      composition_buffer_id_(
        context->storage->InternString("frame.buffer.composition")),
      post_buffer_id_(
        context->storage->InternString("frame.buffer.post")),
      present_buffer_id_(
        context->storage->InternString("frame.buffer.present")),
      client_target_buffer_id_(
        context->storage->InternString("frame.buffer.client_target")),
      release_buffer_id_(
        context->storage->InternString("frame.buffer.release")),
      frame_number_key_id_(
        context->storage->InternString("frame_number")) {}


using FrameEvent = protos::pbzero::FrameEvent;

void FrameEventParser::ParseFrameEvent(int64_t timestamp, ConstBytes blob) {
  protos::pbzero::FrameEvent_Decoder frame_event(blob.data, blob.size);
  if (!frame_event.has_buffer_event()) {
    return;
  }

  ConstBytes bufferBlob = frame_event.buffer_event();
  protos::pbzero::FrameEvent_BufferEvent_Decoder event(bufferBlob.data, bufferBlob.size);

  if (!event.has_type() || !event.has_layer_name() || !event.has_buffer_id()) {
    return;
  }

  const int32_t type = event.type();

  StringId name_id;
  switch (type) {
    case FrameEvent::ACQUIRE:
      name_id = acquire_buffer_id_;
      break;
    case FrameEvent::LATCH:
      name_id = latch_buffer_id_;
      break;
    case FrameEvent::COMPOSITION:
      name_id = composition_buffer_id_;
      break;
    case FrameEvent::POST:
      name_id = post_buffer_id_;
      break;
    case FrameEvent::PRESENT:
      name_id = present_buffer_id_;
      break;
    case FrameEvent::CLIENT_TARGET:
      name_id = client_target_buffer_id_;
      break;
    case FrameEvent::RELEASE:
      name_id = release_buffer_id_;
      break;
    default:
      return;
  }

    const std::string layer_name = event.layer_name().ToStdString() + " " + std::to_string(event.frame_number());
    if (layer_ids_.find(layer_name) == layer_ids_.end()) {
      layer_ids_.emplace(layer_name, context_->storage->InternString(base::StringView(layer_name)));
    }

    const uint32_t buffer_id = event.buffer_id();
    const int64_t duration = event.has_duration() ? static_cast<int64_t>(event.duration()) : 0;

    context_->slice_tracker->Scoped(timestamp, buffer_id,
          RefType::kRefTrack, layer_ids_[layer_name], name_id, duration);
}

} // namespace perfetto
} // namespace trace_processor
