/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/importers/ftrace/pixel_mm_kswapd_event_tracker.h"

#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/pixel_mm.pbzero.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"

namespace perfetto {
namespace trace_processor {

PixelMmKswapdEventTracker::PixelMmKswapdEventTracker(TraceProcessorContext* context)
    : context_(context),
      kswapd_efficiency_name_(
          context->storage->InternString("kswapd_efficiency")),
      kswapd_efficiency_pct_name_(
          context->storage->InternString("kswapd_efficiency_pct")),
      pages_scanned_name_(context->storage->InternString("pages scanned")),
      pages_reclaimed_name_(context->storage->InternString("pages reclaimed")) {
}

void PixelMmKswapdEventTracker::ParsePixelMmKswapdWake(int64_t timestamp, uint32_t pid) {
  UniqueTid utid = context_->process_tracker->GetOrCreateThread(pid);
  TrackId details_track = context_->track_tracker->InternThreadTrack(utid);

  context_->slice_tracker->Begin(timestamp, details_track, kNullStringId,
                                  kswapd_efficiency_name_);
  context_->slice_tracker->Begin(timestamp, details_track, kNullStringId,
                                  kswapd_efficiency_pct_name_);
}

void PixelMmKswapdEventTracker::ParsePixelMmKswapdDone(
                                       int64_t timestamp,
                                       uint32_t pid,
                                       protozero::ConstBytes blob) {
  UniqueTid utid = context_->process_tracker->GetOrCreateThread(pid);
  TrackId details_track = context_->track_tracker->InternThreadTrack(utid);

  protos::pbzero::PixelMmKswapdDoneFtraceEvent::Decoder decoder(blob.data, blob.size);

  context_->slice_tracker->End(
      timestamp, details_track, kNullStringId, kswapd_efficiency_name_,
      [this, &decoder](ArgsTracker::BoundInserter* inserter) {
        if (decoder.has_delta_nr_scanned()) {
          inserter->AddArg(
              pages_scanned_name_,
              Variadic::UnsignedInteger(decoder.delta_nr_scanned()));
        }
        if (decoder.has_delta_nr_reclaimed()) {
          inserter->AddArg(
              pages_reclaimed_name_,
              Variadic::UnsignedInteger(decoder.delta_nr_reclaimed()));
        }
      });

  // Rename kswapd_efficiency_pct_name_ slice to include efficiency % and the
  // number of scanned / reclaimed pages.
  auto pct_slice_id = context_->slice_tracker->End(
      timestamp, details_track, kNullStringId, kswapd_efficiency_pct_name_);
  if (pct_slice_id && decoder.has_delta_nr_scanned() &&
      decoder.has_delta_nr_reclaimed()) {
    auto row =
        context_->storage->mutable_slice_table()->FindById(*pct_slice_id);
    if (row) {
      double efficiency_pct =
          static_cast<double>(decoder.delta_nr_reclaimed()) * 100 /
          static_cast<double>(decoder.delta_nr_scanned());

      base::StackString<64> efficiency_string(
          "%.0f%% (%" PRIu64 "/%" PRIu64 ")", efficiency_pct,
          decoder.delta_nr_reclaimed(), decoder.delta_nr_scanned());
      row->set_name(
          context_->storage->InternString(efficiency_string.string_view()));
    }
  }
}

}  // namespace trace_processor
}  // namespace perfetto
