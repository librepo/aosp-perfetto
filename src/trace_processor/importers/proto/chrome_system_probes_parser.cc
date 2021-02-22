/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "src/trace_processor/importers/proto/chrome_system_probes_parser.h"

#include <set>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/protozero/proto_decoder.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/storage/metadata.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/trace/ps/process_stats.pbzero.h"
#include "protos/perfetto/trace/ps/process_tree.pbzero.h"
#include "protos/perfetto/trace/sys_stats/sys_stats.pbzero.h"

namespace perfetto {
namespace trace_processor {

ChromeSystemProbesParser::ChromeSystemProbesParser(
    TraceProcessorContext* context)
    : context_(context),
      is_peak_rss_resettable_id_(
          context->storage->InternString("is_peak_rss_resettable")),
      chrome_private_footprint_kb_(
          context->storage->InternString("chrome.private_footprint_kb")),
      chrome_peak_resident_set_kb_(
          context->storage->InternString("chrome.peak_resident_set_kb")) {
  using ProcessStats = protos::pbzero::ProcessStats;
  proc_stats_process_names_
      [ProcessStats::Process::kChromePrivateFootprintKbFieldNumber] =
          chrome_private_footprint_kb_;
  proc_stats_process_names_
      [ProcessStats::Process::kChromePeakResidentSetKbFieldNumber] =
          chrome_peak_resident_set_kb_;
}

void ChromeSystemProbesParser::ParseProcessStats(int64_t ts, ConstBytes blob) {
  protos::pbzero::ProcessStats::Decoder stats(blob.data, blob.size);
  for (auto it = stats.processes(); it; ++it) {
    // Maps a process counter field it to its value.
    // E.g., 4 := 1024 -> "mem.rss.anon" := 1024.
    std::unordered_map<size_t, int64_t> counter_values;
    std::unordered_map<size_t, bool> has_counter;

    protozero::ProtoDecoder proc(*it);
    uint32_t pid = 0;
    bool is_peak_rss_resettable = false;
    bool has_peak_rrs_resettable = false;
    for (auto fld = proc.ReadField(); fld.valid(); fld = proc.ReadField()) {
      if (fld.id() == protos::pbzero::ProcessStats::Process::kPidFieldNumber) {
        pid = fld.as_uint32();
        continue;
      }
      if (fld.id() == protos::pbzero::ProcessStats::Process::
                          kIsPeakRssResettableFieldNumber) {
        is_peak_rss_resettable = fld.as_bool();
        has_peak_rrs_resettable = true;
        continue;
      }

      bool needs_parsing = proc_stats_process_names_.count(fld.id()) != 0;
      if (needs_parsing) {
        counter_values[fld.id()] = fld.as_int64() * 1024;
        has_counter[fld.id()] = true;
      }
    }

    if (has_peak_rrs_resettable) {
      UniquePid upid = context_->process_tracker->GetOrCreateProcess(pid);
      context_->process_tracker->AddArgsTo(upid).AddArg(
          is_peak_rss_resettable_id_,
          Variadic::Boolean(is_peak_rss_resettable));
    }

    for (const auto fields_it : proc_stats_process_names_) {
      uint64_t field_id = fields_it.first;
      if (!has_counter[field_id] || field_id ==
                                        protos::pbzero::ProcessStats::Process::
                                            kIsPeakRssResettableFieldNumber) {
        continue;
      }

      // Lookup the interned string id from the field name using the
      // pre-cached |proc_stats_process_names_| map.
      StringId name = proc_stats_process_names_[field_id];
      UniquePid upid = context_->process_tracker->GetOrCreateProcess(pid);
      TrackId track =
          context_->track_tracker->InternProcessCounterTrack(name, upid);
      int64_t value = counter_values[field_id];
      context_->event_tracker->PushCounter(ts, static_cast<double>(value),
                                           track);
    }
  }
}

}  // namespace trace_processor
}  // namespace perfetto
