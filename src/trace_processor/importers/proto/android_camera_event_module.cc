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

#include "src/trace_processor/importers/proto/android_camera_event_module.h"

#include <cinttypes>
#include <cstdint>
#include <utility>

#include "perfetto/ext/base/string_utils.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_compressor.h"
#include "src/trace_processor/importers/common/tracks.h"
#include "src/trace_processor/importers/proto/packet_sequence_state_generation.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/sorter/trace_sorter.h"
#include "src/trace_processor/storage/trace_storage.h"

#include "protos/perfetto/trace/android/camera_event.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_processor {

using perfetto::protos::pbzero::TracePacket;

AndroidCameraEventModule::AndroidCameraEventModule(
    TraceProcessorContext* context)
    : context_(context) {
  RegisterForField(TracePacket::kAndroidCameraFrameEventFieldNumber, context);
}

AndroidCameraEventModule::~AndroidCameraEventModule() = default;

ModuleResult AndroidCameraEventModule::TokenizePacket(
    const protos::pbzero::TracePacket::Decoder& decoder,
    TraceBlobView* packet,
    int64_t /*packet_timestamp*/,
    RefPtr<PacketSequenceStateGeneration> state,
    uint32_t field_id) {
  if (field_id != TracePacket::kAndroidCameraFrameEventFieldNumber) {
    return ModuleResult::Ignored();
  }
  const auto android_camera_frame_event =
      protos::pbzero::AndroidCameraFrameEvent::Decoder(
          decoder.android_camera_frame_event());
  context_->sorter->PushTracePacket(
      android_camera_frame_event.request_processing_started_ns(),
      std::move(state), std::move(*packet), context_->machine_id());
  return ModuleResult::Handled();
}

void AndroidCameraEventModule::ParseTracePacketData(
    const TracePacket::Decoder& decoder,
    int64_t /*ts*/,
    const TracePacketData&,
    uint32_t field_id) {
  if (field_id != TracePacket::kAndroidCameraFrameEventFieldNumber) {
    return;
  }
  InsertCameraFrameSlices(decoder.android_camera_frame_event());
}

void AndroidCameraEventModule::InsertCameraFrameSlices(
    protozero::ConstBytes bytes) {
  constexpr auto kBlueprint = TrackCompressor::SliceBlueprint(
      "android_camera_event",
      tracks::Dimensions(tracks::UintDimensionBlueprint("android_camera_id")),
      tracks::FnNameBlueprint([](uint32_t camera_id) {
        return base::StackString<32>("Camera %u Frames", camera_id);
      }));

  protos::pbzero::AndroidCameraFrameEvent::Decoder evt(bytes);

  // Slice for frame accept delay
  StringId accept_slice_name = context_->storage->InternString(
      base::StackString<32>("Accept Frame %" PRId64, evt.frame_number())
          .string_view());
  const int64_t request_received_timestamp_ns = evt.request_received_ns();
  const int64_t accept_duration_ns =
      evt.request_processing_started_ns() - request_received_timestamp_ns;
  TrackId accept_track_id = context_->track_compressor->InternScoped(
      kBlueprint, tracks::Dimensions(evt.camera_id()),
      request_received_timestamp_ns, accept_duration_ns);
  context_->slice_tracker->Scoped(
      request_received_timestamp_ns, accept_track_id,
      /*category=*/kNullStringId, accept_slice_name, accept_duration_ns);

  // Slice for frame pipeline delay
  StringId pipeline_slice_name = context_->storage->InternString(
      base::StackString<32>("Frame %" PRId64, evt.frame_number())
          .string_view());
  int64_t processing_started_timestamp_ns = evt.request_processing_started_ns();
  int64_t pipeline_duration_ns =
      evt.responses_all_sent_ns() - evt.request_processing_started_ns();

  TrackId pipeline_track_id = context_->track_compressor->InternScoped(
      kBlueprint, tracks::Dimensions(evt.camera_id()),
      processing_started_timestamp_ns, pipeline_duration_ns);
  context_->slice_tracker->Scoped(
      processing_started_timestamp_ns, pipeline_track_id,
      /*category=*/kNullStringId, pipeline_slice_name, pipeline_duration_ns);
}

}  // namespace perfetto::trace_processor
