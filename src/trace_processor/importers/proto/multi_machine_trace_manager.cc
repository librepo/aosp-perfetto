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

#include "src/trace_processor/importers/proto/multi_machine_trace_manager.h"

#include "src/trace_processor/importers/common/args_translation_table.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/clock_converter.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/importers/common/mapping_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/sched_event_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/proto/default_modules.h"
#include "src/trace_processor/importers/proto/perf_sample_tracker.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/importers/proto/proto_trace_parser.h"
#include "src/trace_processor/importers/proto/proto_trace_reader.h"
#include "src/trace_processor/sorter/trace_sorter.h"

namespace perfetto {
namespace trace_processor {
namespace {
MultiMachineTraceManager::ProtoImporterModuleFactory
    g_additional_modules_factory = nullptr;
}

MultiMachineTraceManager::MultiMachineTraceManager(
    TraceProcessorContext* default_context)
    : default_context_(default_context) {
  PERFETTO_DCHECK(default_context && !default_context_->machine_id);
}

// static
void MultiMachineTraceManager::EnableAdditionalModules(
    ProtoImporterModuleFactory factory) {
  g_additional_modules_factory = factory;
}

TraceProcessorContext* MultiMachineTraceManager::GetOrCreateContext(
    MachineId _machine_id) {
  auto it = std::find_if(remote_machine_contexts_.begin(),
                         remote_machine_contexts_.end(),
                         [&](const TraceProcessorContext& ctx) {
                           return ctx.machine_id == _machine_id;
                         });
  if (it != remote_machine_contexts_.end())
    return &*it;

  auto& ctx = remote_machine_contexts_.emplace_back();
  ctx.Init({default_context_->config, default_context_->storage, _machine_id});

  // Register default and additional modules (if enabled).
  RegisterDefaultModules(&ctx);
  if (g_additional_modules_factory) {
    g_additional_modules_factory(&ctx);
  }

  return &ctx;
}

ProtoTraceReader* MultiMachineTraceManager::GetOrCreateReader(
    MachineId machine_id) {
  auto it = std::find_if(
      remote_machine_readers_.begin(), remote_machine_readers_.end(),
      [&](const std::pair<MachineId, std::unique_ptr<ProtoTraceReader>>& item) {
        return item.first == machine_id;
      });
  if (it != remote_machine_readers_.end())
    return it->second.get();

  TraceProcessorContext* context = GetOrCreateContext(machine_id);
  // Share the sorter, but enable for the parser.
  context->sorter = default_context_->sorter;
  context->sorter->AddMachine(context->machine_id,
                              std::make_unique<ProtoTraceParser>(context));
  context->process_tracker->SetPidZeroIsUpidZeroIdleProcess();

  auto new_reader =
      std::make_pair(machine_id, std::make_unique<ProtoTraceReader>(context));
  remote_machine_readers_.push_back(std::move(new_reader));
  return remote_machine_readers_.back().second.get();
}

}  // namespace trace_processor
}  // namespace perfetto
