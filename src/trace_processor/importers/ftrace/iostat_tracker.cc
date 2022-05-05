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

#include "src/trace_processor/importers/ftrace/iostat_tracker.h"
#include "protos/perfetto/trace/ftrace/f2fs.pbzero.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/common/event_tracker.h"

namespace perfetto {
namespace trace_processor {

IostatTracker::IostatTracker(TraceProcessorContext* context)
    : context_(context),
      f2fs_iostat_app_write_id_(context->storage->InternString("app write")),
      f2fs_iostat_app_direct_id_(context->storage->InternString("app direct")),
      f2fs_iostat_app_buffered_id_(
          context->storage->InternString("app buffered")),
      f2fs_iostat_app_mapped_id_(context->storage->InternString("app mapped")),
      f2fs_iostat_fs_data_id_(context->storage->InternString("fs data")),
      f2fs_iostat_fs_node_id_(context->storage->InternString("fs node")),
      f2fs_iostat_fs_meta_id_(context->storage->InternString("fs meta")),
      f2fs_iostat_gc_data_id_(context->storage->InternString("gc data")),
      f2fs_iostat_gc_node_id_(context->storage->InternString("gc node")),
      f2fs_iostat_cp_data_id_(context->storage->InternString("cp data")),
      f2fs_iostat_cp_node_id_(context->storage->InternString("cp node")),
      f2fs_iostat_cp_meta_id_(context->storage->InternString("cp meta")),
      f2fs_iostat_app_read_id_(context->storage->InternString("app read")),
      f2fs_iostat_app_direct_read_id_(
          context->storage->InternString("app direct read")),
      f2fs_iostat_app_buffered_read_id_(
          context->storage->InternString("app buffered read")),
      f2fs_iostat_app_mapped_read_id_(
          context->storage->InternString("app mapped read")),
      f2fs_iostat_fs_data_read_id_(
          context->storage->InternString("fs data read")),
      f2fs_iostat_fs_gdata_read_id_(
          context->storage->InternString("fs gdata read")),
      f2fs_iostat_fs_cdata_read_id_(
          context->storage->InternString("fs cdata read")),
      f2fs_iostat_fs_node_read_id_(
          context->storage->InternString("fs node read")),
      f2fs_iostat_fs_meta_read_id_(
          context->storage->InternString("fs meta read")),
      f2fs_iostat_fs_discard_id_(
          context->storage->InternString("fs discard")) {}

void IostatTracker::ParseF2fsIostat(int64_t timestamp,
                                    protozero::ConstBytes blob) {
  protos::pbzero::F2fsIostatFtraceEvent::Decoder evt(blob.data, blob.size);
  TrackId track;

  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_write_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_wio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_direct_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_dio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_buffered_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_bio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_mapped_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_mio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_data_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_dio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_node_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_nio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_meta_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_mio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_gc_data_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_gc_dio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_gc_node_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_gc_nio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_cp_data_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_cp_dio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_cp_node_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_cp_nio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_cp_meta_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_cp_mio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_read_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_rio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_direct_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_drio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_buffered_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_brio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_app_mapped_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.app_mrio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_data_read_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_drio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_gdata_read_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_gdrio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_cdata_read_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_cdrio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_node_read_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_nrio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_meta_read_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_mrio()), track);
  track = context_->track_tracker->InternGlobalCounterTrack(
      f2fs_iostat_fs_discard_id_);
  context_->event_tracker->PushCounter(
      timestamp, static_cast<double>(evt.fs_discard()), track);
}

}  // namespace trace_processor
}  // namespace perfetto
