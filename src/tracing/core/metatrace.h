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

#ifndef SRC_TRACING_CORE_METATRACE_H_
#define SRC_TRACING_CORE_METATRACE_H_

// This is a convenience wrapper for using the meta-tracing framework.
// This, together with the tracing:trace GN target allows to:
// - Avoid to have to include both base/metatrace.h and the pbzero.h in every
//   file where we want to use meta-tracing.
// - Avoid to have to depend on two targets at the GN level and instead depend
//   only on tracing:metatrace, which wraps both dependencies.

#include "perfetto/base/metatrace.h"
#include "perfetto/trace/perfetto/perfetto_metatrace.pbzero.h"

using PMT = ::perfetto::protos::pbzero::PerfettoMetatrace;

#endif  // SRC_TRACING_CORE_METATRACE_H_
