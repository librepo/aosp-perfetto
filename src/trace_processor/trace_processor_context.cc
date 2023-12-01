/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "src/trace_processor/types/trace_processor_context.h"

#include "src/trace_processor/forwarding_trace_parser.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/args_translation_table.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/importers/common/clock_converter.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/importers/common/deobfuscation_mapping_table.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/importers/common/global_args_tracker.h"
#include "src/trace_processor/importers/common/metadata_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/slice_translation_table.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/ftrace/ftrace_module.h"
#include "src/trace_processor/importers/proto/default_modules.h"
#include "src/trace_processor/importers/proto/heap_profile_tracker.h"
#include "src/trace_processor/importers/proto/perf_sample_tracker.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/importers/proto/proto_trace_parser.h"
#include "src/trace_processor/importers/proto/stack_profile_tracker.h"
#include "src/trace_processor/importers/proto/track_event_module.h"
#include "src/trace_processor/sorter/trace_sorter.h"
#include "src/trace_processor/types/destructible.h"

namespace perfetto {
namespace trace_processor {

TraceProcessorContext::TraceProcessorContext() = default;
TraceProcessorContext::~TraceProcessorContext() = default;

TraceProcessorContext* TraceProcessorContext::GetOrCreateContextForMachine(
    MachineId _machine_id) {
  // This path only happens for the primary context.
  PERFETTO_DCHECK(machine_id == kDefaultMachineId);

  auto it = std::find_if(
      contexts_by_machine.begin(), contexts_by_machine.end(),
      [&](const std::pair<MachineId, TraceProcessorContext>& item) {
        return item.first == _machine_id;
      });
  if (it != contexts_by_machine.end())
    return &it->second;

  auto& created =
      contexts_by_machine.emplace_back(_machine_id, TraceProcessorContext());
  TraceProcessorContext* new_context = &created.second;

  new_context->primary_context = this;
  new_context->machine_id = _machine_id;

  // Copy the config.
  new_context->config = config;

  // The storage is shared by contexts.
  new_context->storage = storage;

  // The trackers keep internal states and are machine-specific. They can't be
  // shared.
  new_context->track_tracker.reset(new TrackTracker(new_context));
  new_context->async_track_set_tracker.reset(
      new AsyncTrackSetTracker(new_context));
  // TODO(chinglinyu): check if we can share or should create new args tracker.
  new_context->args_tracker.reset(new ArgsTracker(new_context));
  new_context->args_translation_table.reset(
      new ArgsTranslationTable(new_context->storage.get()));
  new_context->slice_tracker.reset(new SliceTracker(new_context));
  new_context->slice_translation_table.reset(
      new SliceTranslationTable(new_context->storage.get()));
  new_context->flow_tracker.reset(new FlowTracker(new_context));
  new_context->event_tracker.reset(new EventTracker(new_context));
  new_context->process_tracker.reset(new ProcessTracker(new_context));
  new_context->clock_tracker.reset(new ClockTracker(new_context));
  new_context->clock_converter.reset(new ClockConverter(new_context));
  new_context->heap_profile_tracker.reset(new HeapProfileTracker(new_context));
  new_context->perf_sample_tracker.reset(new PerfSampleTracker(new_context));
  new_context->global_stack_profile_tracker.reset(
      new GlobalStackProfileTracker());
  new_context->metadata_tracker.reset(
      new MetadataTracker(new_context->storage.get()));
  // // TODO(chinglinyu): GlobalArgsTracker may be shared.
  new_context->global_args_tracker.reset(
      new GlobalArgsTracker(new_context->storage.get()));
  {
    // TODO(chinglinyu): descriptor_pool_ should be shared.
    new_context->descriptor_pool_.reset(new DescriptorPool());
  }

  new_context->slice_tracker->SetOnSliceBeginCallback(
      [new_context](TrackId track_id, SliceId slice_id) {
        new_context->flow_tracker->ClosePendingEventsOnTrack(track_id,
                                                             slice_id);
      });
  RegisterDefaultModules(new_context);

  // Register additional modules
  PERFETTO_DCHECK(init_machine_context_fn);
  init_machine_context_fn(new_context);

  return new_context;
}

}  // namespace trace_processor
}  // namespace perfetto
