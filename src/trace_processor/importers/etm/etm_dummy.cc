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

#include "src/trace_processor/importers/etm/etm.h"

#include "src/trace_processor/importers/perf/aux_data_tokenizer.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/importers/perf/perf_tracker.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor::etm {
namespace {
base::StatusOr<std::unique_ptr<perf_importer::AuxDataTokenizer>>
CreateIncrementErrorStatTokenizer(TraceProcessorContext* context,
                                  perf_importer::AuxtraceInfoRecord) {
  context->storage->IncrementStats(stats::etm_no_importer);
  return std::unique_ptr<perf_importer::AuxDataTokenizer>(
      new perf_importer::DummyAuxDataTokenizer(context));
}
}  // namespace

void SetupContext(TraceProcessorContext* context) {
  perf_importer::PerfTracker::GetOrCreate(context)->RegisterAuxTokenizer(
      PERF_AUXTRACE_CS_ETM, CreateIncrementErrorStatTokenizer);
}

void RegisterWithEngine(PerfettoSqlEngine&, TraceStorage*) {}

}  // namespace perfetto::trace_processor::etm
