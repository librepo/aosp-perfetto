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

#include "src/trace_processor/importers/proto/surfaceflinger_layers_snapshot_parser.h"

#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"

#include "src/trace_processor/types/trace_processor_context.h"
#include "protos/perfetto/trace/android/surfaceflinger_layers.pbzero.h"


namespace perfetto {
namespace trace_processor {

//using LayersProto = protos::pbzero::LayersProto;
//using LayersProtoDecoder = protos::pbzero::LayersProto_Decoder

SurfaceFlingerLayersSnapshotParser::SurfaceFlingerLayersSnapshotParser(
    TraceProcessorContext* context)
    : context_(context)
{}

void SurfaceFlingerLayersSnapshotParser::Parse(int64_t timestamp, protozero::ConstBytes blob) {
  protos::pbzero::LayersSnapshotProto::Decoder snapshotDecoder(blob.data, blob.size);

  tables::SurfaceFlingerLayersSnapshotTable::Row row;
  row.timestamp = timestamp;
  row.vsyncid = snapshotDecoder.vsync_id();

  const auto rowId = context_->storage->mutable_surfaceflinger_layers_snapshot_table()->Insert(row).id;
  (void) rowId;

  //for (auto it = layersDecoder.layers(); it; ++it) {
  //  protos::pbzero::LayerProto::Decoder layerDecoder(it->data(), it->size());
  //}

  //ConstBytes bufferBlob = frame_event.buffer_event();
  //protos::pbzero::GraphicsFrameEvent_BufferEvent_Decoder event(bufferBlob.data,
  //                                                             bufferBlob.size);
  //if (CreateBufferEvent(timestamp, event)) {
  //  // Create a phase event only if the buffer event finishes successfully
  //  CreatePhaseEvent(timestamp, event);
  //}
}

}  // namespace trace_processor
}  // namespace perfetto
