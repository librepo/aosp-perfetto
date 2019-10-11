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

#ifndef SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULES_H_
#define SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULES_H_

// -----------------------------------------------------------------------------
// Subclasses of ProtoTraceModule should be registered in this file by:
// 1) Adding an include to the module's header.
// 2) Adding an entry in the PERFETTO_TP_MODULES macro definition.
//
// To conditionally disable a module at compile time, define a build flag in
// gn/perfetto.gni and gn/BUILD.gn and (see also examples below):
// 1) wrap the include with an "#if PERFETTO_BUILDFLAG(MY_BUILDFLAG)".
// 2) wrap the PERFETTO_TP_MODULES entry with
//    "PERFETTO_IF_BUILDFLAG(MY_BUILDFLAG, ...)".
// -----------------------------------------------------------------------------

#include "perfetto/base/build_config.h"

// --- Includes for modules. ---------------------------------------------------

#if PERFETTO_BUILDFLAG(PERFETTO_TP_FTRACE)
#include "src/trace_processor/proto_trace_modules/ftrace_module.h"
#endif  // PERFETTO_BUILDFLAG(PERFETTO_TP_FTRACE)

#if PERFETTO_BUILDFLAG(PERFETTO_TP_TRACK_EVENT)
#include "src/trace_processor/proto_trace_modules/track_event_module.h"
#endif  // PERFETTO_BUILDFLAG(PERFETTO_TP_TRACK_EVENT)

// --- Registration of modules. ------------------------------------------------

#define PERFETTO_TP_MODULES(M)                                              \
  PERFETTO_IF_BUILDFLAG(PERFETTO_TP_FTRACE, M(FtraceModule, ftrace_module)) \
  PERFETTO_IF_BUILDFLAG(PERFETTO_TP_TRACK_EVENT,                            \
                        M(TrackEventModule, empty_module))

#endif  // SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULES_H_
