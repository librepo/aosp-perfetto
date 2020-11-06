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

#include "src/trace_processor/importers/proto/frame_timeline_event_parser.h"

#include <inttypes.h>

#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/proto/async_track_set_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"

namespace perfetto {
namespace trace_processor {

FrameTimelineEventParser::FrameTimelineEventParser(
    TraceProcessorContext* context)
    : context_(context),
      jank_type_ids_{
          {context->storage->InternString("Unspecified Jank") /* JANK_UNSPECIFIED */,
           context->storage->InternString("No Jank") /* JANK_NONE */,
           context->storage->InternString("SurfaceFlinger Scheduling") /* JANK_SF_SCHEDULING */,
           context->storage->InternString("Prediction Error") /* JANK_PREDICTION_ERROR */,
           context->storage->InternString("Display HAL") /* JANK_DISPLAY_HAL */,
           context->storage->InternString("SurfaceFligner Deadline Missed") /*JANK_SF_DEADLINE_MISSED */,
           context->storage->InternString("App Deadline Missed") /* JANK_APP_DEADLINE_MISSED */,
           context->storage->InternString("Buffer Stuffing") /* JANK_BUFFER_STUFFING */,
           context->storage->InternString("Unknown Jank") /* JANK_UNKNOWN */ }},
      present_type_ids_{
          {context->storage->InternString("Unspecified Present") /* PRESENT_UNSPECIFIED */,
           context->storage->InternString("On-time Present") /* PRESENT_ON_TIME */,
           context->storage->InternString("Late Present") /* PRESENT_LATE */,
           context->storage->InternString("Early Present") /* PRESENT_EARLY */,
           context->storage->InternString("Dropped Frame") /* PRESENT_DROPPED */ }} {}

void FrameTimelineEventParser::ParseDisplayFrame(ConstBytes bufferBlob) {
  DisplayFrameDecoder event(bufferBlob.data,
                                                               bufferBlob.size);
  if (!event.has_token()) {
    context_->storage->IncrementStats(stats::frame_timeline_event_parser_errors);
    PERFETTO_ELOG("DisplayFrameEvent with missing token");
    return;
  }

  if (!event.has_pid()) {
    context_->storage->IncrementStats(stats::frame_timeline_event_parser_errors);
    PERFETTO_ELOG("DisplayFrameEvent with missing pid");
    return;
  }

  int64_t token = event.token();
  StringId name_id = context_->storage->InternString(base::StringView(std::to_string(token)));

  UniquePid upid = context_->process_tracker->GetOrCreateProcess(static_cast<uint32_t>(event.pid()));
  auto expected_track_set_id = context_->async_track_set_tracker->InternFrameTimelineSet(upid, 0);
  auto actual_track_set_id = context_->async_track_set_tracker->InternFrameTimelineSet(upid, 1);

  tables::ExpectedFrameTimelineSliceTable::Row expected_row;
  expected_row.ts = event.expected_start_ns();
  expected_row.dur = event.expected_end_ns() - expected_row.ts;
  context_->async_track_set_tracker->Begin(expected_track_set_id, /*cookie*/0);
  expected_row.track_id = context_->async_track_set_tracker->End(expected_track_set_id, /*cookie*/0);
  expected_row.name = name_id;

  expected_row.display_frame_token = token;
  expected_row.upid = upid;
  context_->slice_tracker->ScopedFrameTimeline(expected_row);

  tables::ActualFrameTimelineSliceTable::Row actual_row;
  actual_row.ts = event.actual_start_ns();
  actual_row.dur = event.actual_end_ns() - actual_row.ts;
  context_->async_track_set_tracker->Begin(actual_track_set_id, /*cookie*/1);
  actual_row.track_id = context_->async_track_set_tracker->End(actual_track_set_id, /*cookie*/1);
  actual_row.name = name_id;
  actual_row.display_frame_token = token;
  actual_row.upid = upid;
  actual_row.present_type = present_type_ids_[static_cast<size_t>(event.present_type())];
  actual_row.on_time_finish = event.on_time_finish();
  actual_row.gpu_composition = event.gpu_composition();
  actual_row.jank_type = jank_type_ids_[static_cast<size_t>(event.jank_type())];
  context_->slice_tracker->ScopedFrameTimeline(actual_row);
}

void FrameTimelineEventParser::ParseSurfaceFrame(ConstBytes bufferBlob) {
  SurfaceFrameDecoder event(bufferBlob.data,
                                                               bufferBlob.size);
  if (!event.has_token()) {
    context_->storage->IncrementStats(stats::frame_timeline_event_parser_errors);
    PERFETTO_ELOG("SurfaceFrameEvent with missing token");
    return;
  }

  if (!event.has_display_frame_token()) {
    context_->storage->IncrementStats(stats::frame_timeline_event_parser_errors);
    PERFETTO_ELOG("SurfaceFrameEvent with missing DisplayFrame token");
    return;
  }

  if (!event.has_pid()) {
    context_->storage->IncrementStats(stats::frame_timeline_event_parser_errors);
    PERFETTO_ELOG("SurfaceFrameEvent with missing pid");
    return;
  }

  PERFETTO_ELOG("Layer name - %s", event.layer_name().data);
  int64_t token = event.token();
  int64_t display_frame_token = event.display_frame_token();
  StringId layer_name_id;
  if (event.has_layer_name())
    layer_name_id = context_->storage->InternString(base::StringView(event.layer_name()));
  StringId name_id = context_->storage->InternString(base::StringView(std::to_string(token)));

  UniquePid upid = context_->process_tracker->GetOrCreateProcess(static_cast<uint32_t>(event.pid()));
  auto expected_track_set_id = context_->async_track_set_tracker->InternFrameTimelineSet(upid, 0);
  auto actual_track_set_id = context_->async_track_set_tracker->InternFrameTimelineSet(upid, 1);

  tables::ExpectedFrameTimelineSliceTable::Row expected_row;
  expected_row.ts = event.expected_start_ns();
  expected_row.dur = event.expected_end_ns() - expected_row.ts;
  expected_row.track_id = context_->async_track_set_tracker->Begin(expected_track_set_id, /*cookie*/0);
  /*expected_row.track_id = */context_->async_track_set_tracker->End(expected_track_set_id, /*cookie*/0);
  expected_row.name = name_id;

  expected_row.surface_frame_token = token;
  expected_row.display_frame_token = display_frame_token;
  expected_row.upid = upid;
  expected_row.layer_name = layer_name_id;
  context_->slice_tracker->ScopedFrameTimeline(expected_row);

  tables::ActualFrameTimelineSliceTable::Row actual_row;
  actual_row.ts = event.actual_start_ns();
  actual_row.dur = event.actual_end_ns() - actual_row.ts;
  actual_row.track_id = context_->async_track_set_tracker->Begin(actual_track_set_id, /*cookie*/1);
  /*actual_row.track_id = */context_->async_track_set_tracker->End(actual_track_set_id, /*cookie*/1);
  actual_row.name = name_id;
  actual_row.surface_frame_token = token;
  actual_row.display_frame_token = display_frame_token;
  actual_row.upid = upid;
  actual_row.layer_name = layer_name_id;
  actual_row.present_type = present_type_ids_[static_cast<size_t>(event.present_type())];
  actual_row.on_time_finish = event.on_time_finish();
  actual_row.gpu_composition = event.gpu_composition();
  actual_row.jank_type = jank_type_ids_[static_cast<size_t>(event.jank_type())];
  context_->slice_tracker->ScopedFrameTimeline(actual_row);

}
/*
void FrameTimelineEventParser::ParseSurfaceFrame(ConstBytes bufferBlob) {
  protos::pbzero::FrameTimelineEvent_SurfaceFrame_Decoder surfaceFrame(bufferBlob.data,
                                                               bufferBlob.size);
  PERFETTO_ELOG("Surface Frame");
  PERFETTO_ELOG("token = %" PRId64 "", surfaceFrame.token());
  PERFETTO_ELOG("layer = %s", surfaceFrame.layer_name().data);
  PERFETTO_ELOG("pid = %d", surfaceFrame.pid());
  //ConstBytes expected_= surfaceFrame.expected_imeline();
  //protos::pbzero::FrameTimelineEvent_Timeline_Decoder expected_expected_data, expected_size);
  PERFETTO_ELOG("Expected - Start = %" PRId64 ", End = %" PRId64 "", surfaceFrame.expected_start_ns(), surfaceFrame.expected_end_ns());

  //ConstBytes actual_= surfaceFrame.actual_timeline();
  //protos::pbzero::FrameTimelineEvent_Timeline_Decoder actual_timeline_event_sf(actual_data, actual_size);
  PERFETTO_ELOG("Actual - Start = %" PRId64 ", End = %" PRId64 "", surfaceFrame.actual_start_ns(), surfaceFrame.actual_end_ns());

  PERFETTO_ELOG("Present type = %d", surfaceFrame.present_type());
  PERFETTO_ELOG("On time finish - %d", surfaceFrame.on_time_finish());
  if (surfaceFrame.has_gpu_composition()) {
    PERFETTO_ELOG("Gpu composition - %d",surfaceFrame.gpu_composition());
  }
  PERFETTO_ELOG("Jank type - %d", surfaceFrame.jank_type());
  PERFETTO_ELOG("Display Frame token - %" PRId64 "", surfaceFrame.display_frame_token());
  PERFETTO_ELOG("\n\n");
}
*/
void FrameTimelineEventParser::ParseFrameTimelineEvent(int64_t timestamp,
                                                       ConstBytes blob) {
  protos::pbzero::FrameTimelineEvent_Decoder frame_event(blob.data, blob.size);
  context_->storage->InternString("Adi");
  PERFETTO_ELOG("Time - %" PRId64 "", timestamp);
  if (frame_event.has_display_frame()) {
    ParseDisplayFrame(frame_event.display_frame());
  } else if (frame_event.has_surface_frame()) {
    ParseSurfaceFrame(frame_event.surface_frame());
  } else {
    PERFETTO_ELOG("Error received");
  }
}
}  // namespace trace_processor
}  // namespace perfetto
