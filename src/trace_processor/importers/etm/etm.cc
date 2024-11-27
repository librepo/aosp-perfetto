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

#include "src/trace_processor/importers/etm/etm_tracker.h"
#include "src/trace_processor/importers/etm/etm_v4_stream_demultiplexer.h"
#include "src/trace_processor/importers/perf/perf_tracker.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/operators/etm_decode_trace_vtable.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor::etm {

void SetupContext(TraceProcessorContext* context) {
  context->etm_tracker.reset(new EtmTracker(context));
  perf_importer::PerfTracker::GetOrCreate(context)->RegisterAuxTokenizer(
      PERF_AUXTRACE_CS_ETM, &EtmV4StreamDemultiplexer::Create);
}

void RegisterWithEngine(PerfettoSqlEngine& engine, TraceStorage* storage) {
  engine.sqlite_engine()->RegisterVirtualTableModule<EtmDecodeTraceVtable>(
      "__intrinsic_etm_decode_trace", storage);
}

}  // namespace perfetto::trace_processor::etm
