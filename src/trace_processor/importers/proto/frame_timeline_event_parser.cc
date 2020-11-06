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
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"

namespace perfetto {
namespace trace_processor {

FrameTimelineEventParser::FrameTimelineEventParser(
    TraceProcessorContext* context)
    : context_(context) {}

void FrameTimelineEventParser::ParseDisplayFrame(ConstBytes bufferBlob) {
  protos::pbzero::FrameTimelineEvent_DisplayFrame_Decoder event(bufferBlob.data,
                                                               bufferBlob.size);
  PERFETTO_ELOG("DP token = %" PRId64 "", event.token());
//  ConstBytes expected = event.expected_imeline();
  //protos::pbzero::FrameTimelineEvent_Timeline_Decoder expected_xpected.data, expected.size);
  PERFETTO_ELOG("Expected - Start = %" PRId64 ", End = %" PRId64 "", event.expected_start_ns(), event.expected_end_ns());

  //ConstBytes actual = event.actual_timeline();
  //protos::pbzero::FrameTimelineEvent_Timeline_Decoder actual_timeline_event(actual.data, actual.size);
  PERFETTO_ELOG("Actual - Start = %" PRId64 ", End = %" PRId64 "", event.actual_start_ns(), event.actual_end_ns());

  PERFETTO_ELOG("Present type = %d", event.present_type());
  PERFETTO_ELOG("On time finish - %d", event.on_time_finish());
  PERFETTO_ELOG("GPU comp - %d", event.gpu_composition());
  PERFETTO_ELOG("Jank type - %d", event.jank_type());
  PERFETTO_ELOG("\n\n");
}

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
/*
  if (!frame_event.has_display_frame()) {
    PERFETTO_ELOG("No display frames received");
    return;
  }

  ConstBytes bufferBlob = frame_event.display_frame();
  protos::pbzero::FrameTimelineEvent_DisplayFrame_Decoder event(bufferBlob.data,
                                                               bufferBlob.size);
  PERFETTO_ELOG("DP token = %" PRId64 "", event.token());
//  ConstBytes expected = event.expected_imeline();
  //protos::pbzero::FrameTimelineEvent_Timeline_Decoder expected_xpected.data, expected.size);
  PERFETTO_ELOG("Expected - Start = %" PRId64 ", End = %" PRId64 "", event.expected_start_ns(), event.expected_end_ns());

  //ConstBytes actual = event.actual_timeline();
  //protos::pbzero::FrameTimelineEvent_Timeline_Decoder actual_timeline_event(actual.data, actual.size);
  PERFETTO_ELOG("Actual - Start = %" PRId64 ", End = %" PRId64 "", event.actual_start_ns(), event.actual_end_ns());

  PERFETTO_ELOG("Present type = %d", event.present_type());
  PERFETTO_ELOG("On time finish - %d", event.on_time_finish());
  PERFETTO_ELOG("GPU comp - %d", event.gpu_composition());
  PERFETTO_ELOG("Jank type - %d", event.jank_type());
  PERFETTO_ELOG("\n\n");

  if (!event.has_surface_frames()) {
    PERFETTO_ELOG("No surface frames");
    return;
  }

  for (auto it = event.surface_frames(); it; ++it) {
    protos::pbzero::FrameTimelineEvent_SurfaceFrame_Decoder surfaceFrame(*it);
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
    PERFETTO_ELOG("\n\n");

  }

}
*/
}  // namespace trace_processor
}  // namespace perfetto
