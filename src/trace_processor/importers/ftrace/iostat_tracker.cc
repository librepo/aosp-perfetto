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
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"

namespace perfetto {
namespace trace_processor {

IostatTracker::IostatTracker(TraceProcessorContext* context)
    : context_(context),
      f2fs_iostat_app_write_id_(
          context->storage->InternString("write_app_total")),
      f2fs_iostat_app_direct_id_(
          context->storage->InternString("write_app_direct")),
      f2fs_iostat_app_buffered_id_(
          context->storage->InternString("write_app_buffered")),
      f2fs_iostat_app_mapped_id_(
          context->storage->InternString("write_app_mapped")),
      f2fs_iostat_fs_data_id_(context->storage->InternString("write_fs_data")),
      f2fs_iostat_fs_node_id_(context->storage->InternString("write_fs_node")),
      f2fs_iostat_fs_meta_id_(context->storage->InternString("write_fs_meta")),
      f2fs_iostat_gc_data_id_(context->storage->InternString("write_gc_data")),
      f2fs_iostat_gc_node_id_(context->storage->InternString("write_gc_node")),
      f2fs_iostat_cp_data_id_(context->storage->InternString("write_cp_data")),
      f2fs_iostat_cp_node_id_(context->storage->InternString("write_cp_node")),
      f2fs_iostat_cp_meta_id_(context->storage->InternString("write_cp_meta")),
      f2fs_iostat_app_read_id_(
          context->storage->InternString("read_app_total")),
      f2fs_iostat_app_direct_read_id_(
          context->storage->InternString("read_app_direct")),
      f2fs_iostat_app_buffered_read_id_(
          context->storage->InternString("read_app_buffered")),
      f2fs_iostat_app_mapped_read_id_(
          context->storage->InternString("read_app_mapped")),
      f2fs_iostat_fs_data_read_id_(
          context->storage->InternString("read_fs_data")),
      f2fs_iostat_fs_gdata_read_id_(
          context->storage->InternString("read_fs_gdata")),
      f2fs_iostat_fs_cdata_read_id_(
          context->storage->InternString("read_fs_cdata")),
      f2fs_iostat_fs_node_read_id_(
          context->storage->InternString("read_fs_node")),
      f2fs_iostat_fs_meta_read_id_(
          context->storage->InternString("read_fs_meta")),
      f2fs_iostat_fs_discard_id_(
          context->storage->InternString("other_fs_discard")) {}

void IostatTracker::ParseF2fsIostat(int64_t timestamp,
                                    protozero::ConstBytes blob) {
  protos::pbzero::F2fsIostatFtraceEvent::Decoder evt(blob.data, blob.size);
  auto push_counter = [this, timestamp](StringId track_name, uint64_t value) {
    TrackId track =
        context_->track_tracker->InternGlobalCounterTrack(track_name);
    context_->event_tracker->PushCounter(timestamp, static_cast<double>(value),
                                         track);
  };

  push_counter(f2fs_iostat_app_write_id_, evt.app_wio());
  push_counter(f2fs_iostat_app_direct_id_, evt.app_dio());
  push_counter(f2fs_iostat_app_buffered_id_, evt.app_bio());
  push_counter(f2fs_iostat_app_mapped_id_, evt.app_mio());
  push_counter(f2fs_iostat_fs_data_id_, evt.fs_dio());
  push_counter(f2fs_iostat_fs_node_id_, evt.fs_nio());
  push_counter(f2fs_iostat_fs_meta_id_, evt.fs_mio());
  push_counter(f2fs_iostat_gc_data_id_, evt.fs_gc_dio());
  push_counter(f2fs_iostat_gc_node_id_, evt.fs_gc_nio());
  push_counter(f2fs_iostat_cp_data_id_, evt.fs_cp_dio());
  push_counter(f2fs_iostat_cp_node_id_, evt.fs_cp_nio());
  push_counter(f2fs_iostat_cp_meta_id_, evt.fs_cp_mio());
  push_counter(f2fs_iostat_app_read_id_, evt.app_rio());
  push_counter(f2fs_iostat_app_direct_read_id_, evt.app_drio());
  push_counter(f2fs_iostat_app_buffered_read_id_, evt.app_brio());
  push_counter(f2fs_iostat_app_mapped_read_id_, evt.app_mrio());
  push_counter(f2fs_iostat_fs_data_read_id_, evt.fs_drio());
  push_counter(f2fs_iostat_fs_gdata_read_id_, evt.fs_gdrio());
  push_counter(f2fs_iostat_fs_cdata_read_id_, evt.fs_cdrio());
  push_counter(f2fs_iostat_fs_node_read_id_, evt.fs_nrio());
  push_counter(f2fs_iostat_fs_meta_read_id_, evt.fs_mrio());
  push_counter(f2fs_iostat_fs_discard_id_, evt.fs_discard());
}

}  // namespace trace_processor
}  // namespace perfetto
