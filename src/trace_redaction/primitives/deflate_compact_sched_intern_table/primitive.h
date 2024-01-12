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

#include "perfetto/base/status.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/framework/primitive.h"

#ifndef SRC_TRACE_REDACTION_PRIMITIVES_DEFLATE_COMPACT_SCHED_INTERN_TABLE_PRIMITIVE_H_
#define SRC_TRACE_REDACTION_PRIMITIVES_DEFLATE_COMPACT_SCHED_INTERN_TABLE_PRIMITIVE_H_

namespace perfetto::trace_redaction {

base::Status DeflateCompactSchedInternTable(Context*, protos::gen::Trace*);

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_PRIMITIVES_DEFLATE_COMPACT_SCHED_INTERN_TABLE_PRIMITIVE_H_
