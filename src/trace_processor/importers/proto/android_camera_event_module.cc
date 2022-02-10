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

#include <sstream>

#include "perfetto/ext/base/string_view.h"
#include "protos/perfetto/trace/android/camera_event.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/tables/slice_tables.h"
#include "src/trace_processor/timestamped_trace_piece.h"

namespace perfetto {
namespace trace_processor {

using perfetto::protos::pbzero::TracePacket;

AndroidCameraEventModule::AndroidCameraEventModule(
    TraceProcessorContext* context)
    : context_(context) {
  RegisterForField(TracePacket::kAndroidCameraFrameEventFieldNumber, context);
}

AndroidCameraEventModule::~AndroidCameraEventModule() = default;

void AndroidCameraEventModule::ParsePacket(const TracePacket::Decoder& decoder,
                                           const TimestampedTracePiece& /*ttp*/,
                                           uint32_t field_id) {
  if (field_id != TracePacket::kAndroidCameraFrameEventFieldNumber) {
    return;
  }
  const auto android_camera_frame_event =
      protos::pbzero::AndroidCameraFrameEvent::Decoder(
          decoder.android_camera_frame_event());
  InsertCameraFrameSlice(android_camera_frame_event);
}

tables::TrackTable::Id AndroidCameraEventModule::LookupOrInsertCameraFrameTrack(
    uint32_t camera_id) {
  auto it = camera_frame_track_ids_.find(camera_id);
  if (it != camera_frame_track_ids_.end()) {
    return it->second;
  }
  auto* tracks = context_->storage->mutable_track_table();
  tables::TrackTable::Row row;
  std::ostringstream name;
  name << "Camera " << camera_id << " Frames";
  row.name = context_->storage->InternString(base::StringView(name.str()));
  const auto& id_and_row = tracks->Insert(row);
  return camera_frame_track_ids_[camera_id] = id_and_row.id;
}

void AndroidCameraEventModule::InsertCameraFrameSlice(
    const protos::pbzero::AndroidCameraFrameEvent::Decoder&
        android_camera_frame_event) {
  auto* slices = context_->storage->mutable_slice_table();
  tables::SliceTable::Row row;
  std::ostringstream name;
  name << "Frame " << android_camera_frame_event.frame_number();
  row.name = context_->storage->InternString(base::StringView(name.str()));
  row.track_id =
      LookupOrInsertCameraFrameTrack(android_camera_frame_event.camera_id());
  row.ts = android_camera_frame_event.request_processing_started_ns();
  row.dur = android_camera_frame_event.responses_all_sent_ns() -
            android_camera_frame_event.request_processing_started_ns();
  slices->Insert(row);
}

}  // namespace trace_processor
}  // namespace perfetto
