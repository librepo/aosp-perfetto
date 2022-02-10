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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ANDROID_CAMERA_EVENT_MODULE_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ANDROID_CAMERA_EVENT_MODULE_H_

#include <cstdint>
#include <unordered_map>

#include "perfetto/ext/base/optional.h"
#include "protos/perfetto/trace/android/camera_event.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/tables/slice_tables.h"
#include "src/trace_processor/tables/track_tables.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

class AndroidCameraEventModule : public ProtoImporterModule {
 public:
  explicit AndroidCameraEventModule(TraceProcessorContext* context);

  ~AndroidCameraEventModule() override;

  void ParsePacket(const protos::pbzero::TracePacket::Decoder& decoder,
                   const TimestampedTracePiece& ttp,
                   uint32_t field_id) override;

 private:
  tables::TrackTable::Id LookupOrInsertCameraFrameTrack(uint32_t camera_id);
  tables::TrackTable::Id LookupOrInsertCameraNodeProcessingTrack(
      int64_t node_id);
  void InsertCameraFrameSlice(
      const protos::pbzero::AndroidCameraFrameEvent::Decoder&
          android_camera_frame_event);
  void InsertCameraNodeProcessingSlice(
      const protos::pbzero::AndroidCameraFrameEvent::
          CameraNodeProcessingDetails::Decoder& android_camera_frame_event,
          uint32_t camera_id,
          int64_t frame_number);

  TraceProcessorContext* context_;
  std::unordered_map<uint32_t, tables::TrackTable::Id> camera_frame_track_ids_;
  std::unordered_map<int64_t, tables::TrackTable::Id>
      camera_node_processing_track_ids_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ANDROID_CAMERA_EVENT_MODULE_H_
