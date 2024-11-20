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

#ifndef SRC_TRACE_PROCESSOR_ETM_ETM_H_
#define SRC_TRACE_PROCESSOR_ETM_ETM_H_

namespace perfetto::trace_processor {
class PerfettoSqlEngine;
class TraceProcessorContext;
class TraceStorage;
namespace etm {

#ifdef PERFETTO_ENABLE_ETM_IMPORTER
void SetupContext(TraceProcessorContext* context);
void RegisterWithEngine(PerfettoSqlEngine& engine, TraceStorage* storage);
#else
inline void SetupContext(TraceProcessorContext*) {}
inline void RegisterWithEngine(PerfettoSqlEngine&, TraceStorage*) {}
#endif

}  // namespace etm
}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_ETM_ETM_H_
