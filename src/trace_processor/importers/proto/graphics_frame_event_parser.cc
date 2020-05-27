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

#include "src/trace_processor/importers/proto/graphics_frame_event_parser.h"

#include <inttypes.h>

#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"

namespace perfetto {
namespace trace_processor {

GraphicsFrameEventParser::GraphicsFrameEventParser(
    TraceProcessorContext* context)
    : context_(context),
      graphics_event_scope_id_(
          context->storage->InternString("graphics_frame_event")),
      unknown_event_name_id_(context->storage->InternString("unknown_event")),
      no_layer_name_name_id_(context->storage->InternString("no_layer_name")),
      layer_name_key_id_(context->storage->InternString("layer_name")),
      event_type_name_ids_{
          {context->storage->InternString(
               "unspecified_event") /* UNSPECIFIED */,
           context->storage->InternString("Dequeue") /* DEQUEUE */,
           context->storage->InternString("Queue") /* QUEUE */,
           context->storage->InternString("Post") /* POST */,
           context->storage->InternString(
               "AcquireFenceSignaled") /* ACQUIRE_FENCE */,
           context->storage->InternString("Latch") /* LATCH */,
           context->storage->InternString(
               "HWCCompositionQueued") /* HWC_COMPOSITION_QUEUED */,
           context->storage->InternString(
               "FallbackComposition") /* FALLBACK_COMPOSITION */,
           context->storage->InternString(
               "PresentFenceSignaled") /* PRESENT_FENCE */,
           context->storage->InternString(
               "ReleaseFenceSignaled") /* RELEASE_FENCE */,
           context->storage->InternString("Modify") /* MODIFY */,
           context->storage->InternString("Detach") /* DETACH */,
           context->storage->InternString("Attach") /* ATTACH */,
           context->storage->InternString("Cancel") /* CANCEL */}} {}

void GraphicsFrameEventParser::BufferEvent(int64_t timestamp,
                                           GraphicsFrameEventDecoder& event) {
  if (!event.has_buffer_id()) {
    context_->storage->IncrementStats(
        stats::graphics_frame_event_parser_errors);
    PERFETTO_ELOG("GraphicsFrameEvent with missing buffer id field.");
    return;
  }

  StringId event_name_id = unknown_event_name_id_;
  if (event.has_type()) {
    const auto type = static_cast<size_t>(event.type());
    if (type < event_type_name_ids_.size()) {
      event_name_id = event_type_name_ids_[type];
      graphics_frame_stats_map_[event.buffer_id()][type] = timestamp;
    } else {
      context_->storage->IncrementStats(
          stats::graphics_frame_event_parser_errors);
      PERFETTO_ELOG("GraphicsFrameEvent with unknown type %zu.", type);
    }
  } else {
    context_->storage->IncrementStats(
        stats::graphics_frame_event_parser_errors);
    PERFETTO_ELOG("GraphicsFrameEvent with missing type field.");
  }

  const uint32_t buffer_id = event.buffer_id();
  StringId layer_name_id;

  if (event.has_layer_name()) {
    const base::StringView layer_name(event.layer_name());
    layer_name_id = context_->storage->InternString(layer_name);
  } else {
    layer_name_id = no_layer_name_name_id_;
  }
  char buffer[4096];
  base::StringWriter track_name(buffer, sizeof(buffer));
  track_name.AppendLiteral("Buffer: ");
  track_name.AppendUnsignedInt(buffer_id);

  const StringId track_name_id =
      context_->storage->InternString(track_name.GetStringView());
  const int64_t duration =
      event.has_duration_ns() ? static_cast<int64_t>(event.duration_ns()) : 0;
  uint32_t frame_number = event.has_frame_number() ? event.frame_number() : 0;

  tables::GpuTrackTable::Row track(track_name_id);
  track.scope = graphics_event_scope_id_;
  TrackId track_id = context_->track_tracker->InternGpuTrack(track);

  {
    char frame_number_buffer[256];
    base::StringWriter frame_numbers(frame_number_buffer,
                                     base::ArraySize(frame_number_buffer));
    frame_numbers.AppendUnsignedInt(frame_number);
    tables::GraphicsFrameSliceTable::Row row;
    row.ts = timestamp;
    row.track_id = track_id;
    row.name = event_name_id;
    row.dur = duration;
    row.frame_number = frame_number;
    row.layer_name = layer_name_id;
    if (event.type() == GraphicsFrameEvent::PRESENT_FENCE) {
      auto acquire_ts =
          graphics_frame_stats_map_[event.buffer_id()]
                                   [GraphicsFrameEvent::ACQUIRE_FENCE];
      auto queue_ts = graphics_frame_stats_map_[event.buffer_id()]
                                               [GraphicsFrameEvent::QUEUE];
      auto latch_ts = graphics_frame_stats_map_[event.buffer_id()]
                                               [GraphicsFrameEvent::LATCH];

      row.queue_to_acquire_time =
          std::max(acquire_ts - queue_ts, static_cast<int64_t>(0));
      row.acquire_to_latch_time = latch_ts - acquire_ts;
      row.latch_to_present_time = timestamp - latch_ts;
    }
    context_->slice_tracker->ScopedFrameEvent(row);
  }
}

void GraphicsFrameEventParser::PhaseEvent(int64_t timestamp,
                                          GraphicsFrameEventDecoder& event) {
  const uint32_t buffer_id = event.buffer_id();
  uint32_t frame_number = event.has_frame_number() ? event.frame_number() : 0;
  StringId layer_name_id;
  if (event.has_layer_name()) {
    const base::StringView layer_name(event.layer_name());
    layer_name_id = context_->storage->InternString(layer_name);
  } else {
    layer_name_id = no_layer_name_name_id_;
  }
  char buffer[4096];
  base::StringWriter track_name(buffer, sizeof(buffer));
  TrackId track_id;
  StringId track_name_id;
  bool start_slice = true;
  switch (event.type()) {
    case GraphicsFrameEvent::DEQUEUE: {
      track_name.AppendLiteral("APP_");
      track_name.AppendUnsignedInt(buffer_id);
      track_name_id =
          context_->storage->InternString(track_name.GetStringView());
      tables::GpuTrackTable::Row app_track(track_name_id);
      app_track.scope = graphics_event_scope_id_;
      track_id = context_->track_tracker->InternGpuTrack(app_track);
      dequeueMap[buffer_id] = track_id;
      lastDequeued[buffer_id] = timestamp;
      break;
    }

    case GraphicsFrameEvent::QUEUE: {
      auto dequeueTime = dequeueMap.find(buffer_id);
      if (dequeueTime != dequeueMap.end()) {
        const auto opt_slice_id = context_->slice_tracker->EndFrameEvent(
            timestamp, dequeueTime->second);
        track_name.AppendUnsignedInt(frame_number);
        if (opt_slice_id) {
          auto* graphics_frame_slice_table =
              context_->storage->mutable_graphics_frame_slice_table();
          // Set the name of the slice to be the frame number since dequeue did
          // not have a frame number at that time.
          uint32_t row_idx =
              *graphics_frame_slice_table->id().IndexOf(*opt_slice_id);
          StringId frame_name_id =
              context_->storage->InternString(track_name.GetStringView());
          graphics_frame_slice_table->mutable_name()->Set(row_idx,
                                                          frame_name_id);
          graphics_frame_slice_table->mutable_frame_number()->Set(row_idx,
                                                                  frame_number);
          dequeueMap.erase(dequeueTime);
        }
      }
      track_name.reset();
      track_name.AppendLiteral("GPU_");
      track_name.AppendUnsignedInt(buffer_id);
      track_name_id =
          context_->storage->InternString(track_name.GetStringView());
      tables::GpuTrackTable::Row gpu_track(track_name_id);
      gpu_track.scope = graphics_event_scope_id_;
      track_id = context_->track_tracker->InternGpuTrack(gpu_track);
      // The AcquireFence might be signaled before receiving a QUEUE event
      // sometimes. In that case, we shouldn't start a slice.
      if (lastAcquired[buffer_id] > lastDequeued[buffer_id] &&
          lastAcquired[buffer_id] < timestamp) {
        start_slice = false;
      }
      queueMap[buffer_id] = track_id;
      break;
    }
    case GraphicsFrameEvent::ACQUIRE_FENCE: {
      auto queueTime = queueMap.find(buffer_id);
      if (queueTime != queueMap.end()) {
        context_->slice_tracker->EndFrameEvent(timestamp, queueTime->second);
        queueMap.erase(queueTime);
      }
      lastAcquired[buffer_id] = timestamp;
      break;
    }
    case GraphicsFrameEvent::LATCH: {
      // Edge case - Sometimes Queue event goes missing. To prevent having a
      // wrong slice info, we try to close any existing APP slice.
      auto dequeueTime = dequeueMap.find(buffer_id);
      if (dequeueTime != dequeueMap.end()) {
        auto args_callback = [this](ArgsTracker::BoundInserter* inserter) {
          base::StringView message =
              "Missing queue event. The slice is now a bit extended than it "
              "might actually have been";
          inserter->AddArg(
              context_->storage->InternString("Details"),
              Variadic::String(context_->storage->InternString(message)));
        };
        const auto opt_slice_id = context_->slice_tracker->EndFrameEvent(
            timestamp, dequeueTime->second, args_callback);
        track_name.reset();
        track_name.AppendUnsignedInt(frame_number);
        if (opt_slice_id) {
          auto* graphics_frame_slice_table =
              context_->storage->mutable_graphics_frame_slice_table();
          // Set the name of the slice to be the frame number since dequeue did
          // not have a frame number at that time.
          uint32_t row_idx =
              *graphics_frame_slice_table->id().IndexOf(*opt_slice_id);
          StringId frame_name_id =
              context_->storage->InternString(track_name.GetStringView());
          graphics_frame_slice_table->mutable_name()->Set(row_idx,
                                                          frame_name_id);
          graphics_frame_slice_table->mutable_frame_number()->Set(row_idx,
                                                                  frame_number);
          dequeueMap.erase(dequeueTime);
        }
      }
      track_name.AppendLiteral("SF_");
      track_name.AppendUnsignedInt(buffer_id);
      track_name_id =
          context_->storage->InternString(track_name.GetStringView());
      tables::GpuTrackTable::Row sf_track(track_name_id);
      sf_track.scope = graphics_event_scope_id_;
      track_id = context_->track_tracker->InternGpuTrack(sf_track);
      latchMap[buffer_id] = track_id;
      break;
    }

    case GraphicsFrameEvent::PRESENT_FENCE: {
      auto latchTime = latchMap.find(buffer_id);
      if (latchTime != latchMap.end()) {
        context_->slice_tracker->EndFrameEvent(timestamp, latchTime->second);
        latchMap.erase(latchTime);
      }
      auto displayTime = displayMap.find(layer_name_id);
      if (displayTime != displayMap.end()) {
        context_->slice_tracker->EndFrameEvent(timestamp, displayTime->second);
        displayMap.erase(displayTime);
      }
      base::StringView layerName(event.layer_name());
      track_name.AppendLiteral("Display_");
      track_name.AppendString(layerName.substr(0, 10));
      track_name_id =
          context_->storage->InternString(track_name.GetStringView());
      tables::GpuTrackTable::Row display_track(track_name_id);
      display_track.scope = graphics_event_scope_id_;
      track_id = context_->track_tracker->InternGpuTrack(display_track);
      displayMap[layer_name_id] = track_id;
      break;
    }

    default:
      start_slice = false;
  }

  if (start_slice) {
    tables::GraphicsFrameSliceTable::Row slice;
    slice.ts = timestamp;
    slice.track_id = track_id;
    slice.layer_name = layer_name_id;
    track_name.reset();
    // If the frame_number is known, set it as the name of the slice.
    // If not known (DEQUEUE), set the name as the timestamp.
    if (frame_number != 0) {
      track_name.AppendUnsignedInt(frame_number);
    } else {
      track_name.AppendInt(timestamp);
    }
    slice.name = context_->storage->InternString(track_name.GetStringView());
    slice.frame_number = frame_number;
    context_->slice_tracker->BeginFrameEvent(slice);
  }
}

void GraphicsFrameEventParser::ParseGraphicsFrameEvent(int64_t timestamp,
                                                       ConstBytes blob) {
  protos::pbzero::GraphicsFrameEvent_Decoder frame_event(blob.data, blob.size);
  if (!frame_event.has_buffer_event()) {
    return;
  }

  ConstBytes bufferBlob = frame_event.buffer_event();
  protos::pbzero::GraphicsFrameEvent_BufferEvent_Decoder event(bufferBlob.data,
                                                               bufferBlob.size);
  BufferEvent(timestamp, event);
  PhaseEvent(timestamp, event);
#if 0
  if (!event.has_buffer_id()) {
    context_->storage->IncrementStats(
        stats::graphics_frame_event_parser_errors);
    PERFETTO_ELOG("GraphicsFrameEvent with missing buffer id field.");
    return;
  }

  StringId event_name_id = unknown_event_name_id_;
  if (event.has_type()) {
    const auto type = static_cast<size_t>(event.type());
    if (type < event_type_name_ids_.size()) {
      event_name_id = event_type_name_ids_[type];
      graphics_frame_stats_map_[event.buffer_id()][type] = timestamp;
    } else {
      context_->storage->IncrementStats(
          stats::graphics_frame_event_parser_errors);
      PERFETTO_ELOG("GraphicsFrameEvent with unknown type %zu.", type);
    }
  } else {
    context_->storage->IncrementStats(
        stats::graphics_frame_event_parser_errors);
    PERFETTO_ELOG("GraphicsFrameEvent with missing type field.");
  }

  const uint32_t buffer_id = event.buffer_id();
  StringId layer_name_id;

  if (event.has_layer_name()) {
    const base::StringView layer_name(event.layer_name());
    layer_name_id = context_->storage->InternString(layer_name);
  } else {
    layer_name_id = no_layer_name_name_id_;
  }
  char buffer[4096];
  base::StringWriter track_name(buffer, sizeof(buffer));
  track_name.AppendLiteral("Buffer: ");
  track_name.AppendUnsignedInt(buffer_id);

  const StringId track_name_id =
      context_->storage->InternString(track_name.GetStringView());
  const int64_t duration =
      event.has_duration_ns() ? static_cast<int64_t>(event.duration_ns()) : 0;
  uint32_t frame_number =
      event.has_frame_number() ? event.frame_number() : 0;

  tables::GpuTrackTable::Row track(track_name_id);
  track.scope = graphics_event_scope_id_;
  TrackId track_id = context_->track_tracker->InternGpuTrack(track);

  {
    char frame_number_buffer[256];
    base::StringWriter frame_numbers(frame_number_buffer,
                                     base::ArraySize(frame_number_buffer));
    frame_numbers.AppendUnsignedInt(frame_number);
    tables::GraphicsFrameSliceTable::Row row;
    row.ts = timestamp;
    row.track_id = track_id;
    row.name = event_name_id;
    row.dur = duration;
    row.frame_number = frame_number;
    row.layer_name = layer_name_id;
    if (event.type() == GraphicsFrameEvent::PRESENT_FENCE) {
      auto acquire_ts =
          graphics_frame_stats_map_[event.buffer_id()]
                                   [GraphicsFrameEvent::ACQUIRE_FENCE];
      auto queue_ts =
          graphics_frame_stats_map_[event.buffer_id()][GraphicsFrameEvent::QUEUE];
      auto latch_ts =
          graphics_frame_stats_map_[event.buffer_id()][GraphicsFrameEvent::LATCH];

    row.queue_to_acquire_time =
        std::max(acquire_ts - queue_ts, static_cast<int64_t>(0));
    row.acquire_to_latch_time = latch_ts - acquire_ts;
    row.latch_to_present_time = timestamp - latch_ts;
    }
    context_->slice_tracker->ScopedFrameEvent(row);
  }

  if (event.type() == GraphicsFrameEvent::DEQUEUE) {
    app_track_name_.reset();
    app_track_name_.AppendLiteral("APP_");
    app_track_name_.AppendUnsignedInt(buffer_id);
    const StringId app_track_name_id = context_->storage->InternString(app_track_name_.GetStringView());

    tables::GpuTrackTable::Row app_track(app_track_name_id);
    app_track.scope = graphics_event_scope_id_;
    TrackId app_track_id = context_->track_tracker->InternGpuTrack(app_track);

    tables::GraphicsFrameSliceTable::Row slice;
    slice.ts = timestamp;
    slice.track_id = app_track_id;
    slice.layer_name = layer_name_id;
    app_track_name_.reset();
    app_track_name_.AppendInt(timestamp);
    slice.name = context_->storage->InternString(app_track_name_.GetStringView());
    slice.frame_number = frame_number;
    context_->slice_tracker->BeginFrameEvent(slice);
    dequeueMap[buffer_id] = app_track_id;
    lastDequeued[buffer_id] = timestamp;
  } else if (event.type() == GraphicsFrameEvent::QUEUE) {
    auto dequeueTime = dequeueMap.find(buffer_id);
    if (dequeueTime != dequeueMap.end()) {
      const auto opt_slice_id = context_->slice_tracker->EndFrameEvent(
          timestamp, dequeueTime->second);
      app_track_name_.reset();
      app_track_name_.AppendUnsignedInt(frame_number);
      if (opt_slice_id) {
        auto* graphics_frame_slice_table =
            context_->storage->mutable_graphics_frame_slice_table();

        uint32_t row_idx =
            *graphics_frame_slice_table->id().IndexOf(*opt_slice_id);
        StringId frame_name_id = context_->storage->InternString(
            app_track_name_.GetStringView());
        graphics_frame_slice_table->mutable_name()->Set(row_idx,
                                                          frame_name_id);
        graphics_frame_slice_table->mutable_frame_number()->Set(row_idx,
                                                                 frame_number);
      }
    }

    gpu_track_name_.reset();
    gpu_track_name_.AppendLiteral("GPU_");
    gpu_track_name_.AppendUnsignedInt(buffer_id);
    gpu_track_name_Id = context_->storage->InternString(gpu_track_name_.GetStringView());

    const StringId gpuTrackNameId = gpu_track_name_Id;
          //context_->storage->InternString("GPU");
    tables::GpuTrackTable::Row gpuTrack(gpuTrackNameId);
    gpuTrack.scope = graphics_event_scope_id_;
    gpuTrackId = context_->track_tracker->InternGpuTrack(gpuTrack);

    if (!(lastAcquired[buffer_id] > lastDequeued[buffer_id] && lastAcquired[buffer_id] < timestamp)) {
      tables::GraphicsFrameSliceTable::Row slice;
      slice.ts = timestamp;
      slice.track_id = gpuTrackId;
      gpu_track_name_.reset();
      gpu_track_name_.AppendUnsignedInt(frame_number);
      slice.name = context_->storage->InternString(gpu_track_name_.GetStringView());
        //gpu_track_name_Id;
      slice.frame_number = frame_number;//slice.name;
      slice.layer_name = layer_name_id;
      context_->slice_tracker->BeginFrameEvent(slice);
    }
    queueMap[buffer_id] = gpuTrackId;
  } else if (event.type() == GraphicsFrameEvent::ACQUIRE_FENCE) {
    auto queueTime = queueMap.find(buffer_id);
    if (queueTime != queueMap.end()) {
      /*const auto opt_slice_id = */context_->slice_tracker->EndFrameEvent(
          timestamp, queueTime->second);
    }

    lastAcquired[buffer_id] = timestamp;
  } else if (event.type() == GraphicsFrameEvent::LATCH) {
    sf_track_name_.reset();
    sf_track_name_.AppendLiteral("SF_");
    sf_track_name_.AppendUnsignedInt(buffer_id);
    sf_track_name_Id = context_->storage->InternString(sf_track_name_.GetStringView());

    const StringId sfTrackNameId = sf_track_name_Id;
          //context_->storage->InternString("SF");
    tables::GpuTrackTable::Row sfTrack(sfTrackNameId);
    sfTrack.scope = graphics_event_scope_id_;
    sfTrackId = context_->track_tracker->InternGpuTrack(sfTrack);

    tables::GraphicsFrameSliceTable::Row slice;
    slice.ts = timestamp;
    slice.track_id = sfTrackId;
    slice.layer_name = layer_name_id;
    sf_track_name_.reset();
    sf_track_name_.AppendUnsignedInt(frame_number);
    slice.name = context_->storage->InternString(sf_track_name_.GetStringView());
        //sf_track_name_Id;
    slice.frame_number = frame_number;//slice.name;
    context_->slice_tracker->BeginFrameEvent(slice);
    latchMap[buffer_id] = sfTrackId;
  } else if (event.type() == GraphicsFrameEvent::PRESENT_FENCE) {
    auto latchTime = latchMap.find(buffer_id);
    if (latchTime != latchMap.end()) {
      /*const auto opt_slice_id = */context_->slice_tracker->EndFrameEvent(
          timestamp, latchTime->second);
    }

    auto displayTime = displayMap.find(layer_name_id);
    if (displayTime != displayMap.end()) {
      context_->slice_tracker->EndFrameEvent(timestamp, displayTime->second);
    }

    base::StringView layerName(event.layer_name());
    displayName.reset();
    displayName.AppendLiteral("Display_");
    displayName.AppendString(layerName.substr(0, 10));
    displayNameId = context_->storage->InternString(displayName.GetStringView());

    //const StringId sfTrackNameId = sf_track_name_Id;
          //context_->storage->InternString("SF");
    tables::GpuTrackTable::Row displayTrack(displayNameId);
    displayTrack.scope = graphics_event_scope_id_;
    displayTrackId = context_->track_tracker->InternGpuTrack(displayTrack);

    tables::GraphicsFrameSliceTable::Row slice;
    slice.ts = timestamp;
    slice.track_id = displayTrackId;
    displayName.reset();
    displayName.AppendUnsignedInt(frame_number);
    slice.name = context_->storage->InternString(displayName.GetStringView());
        //sf_track_name_Id;
    slice.layer_name = layer_name_id;
    slice.frame_number = frame_number;//slice.name;
    context_->slice_tracker->BeginFrameEvent(slice);
    displayMap[layer_name_id] = displayTrackId;
  }
#endif
}

}  // namespace trace_processor
}  // namespace perfetto
