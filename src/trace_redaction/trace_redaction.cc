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

#include <string>

#include "framework/context.h"
#include "framework/primitive.h"
#include "include/perfetto/base/status.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "src/trace_redaction/primitives/build_timeline/primitive.h"
#include "src/trace_redaction/primitives/deflate_compact_sched_intern_table/primitive.h"
#include "src/trace_redaction/primitives/drop_ftrace_packets/primitive.h"
#include "src/trace_redaction/primitives/drop_trace_packets/primitive.h"
#include "src/trace_redaction/primitives/find_package_info/primitive.h"
#include "src/trace_redaction/primitives/inflate_compact_sched_intern_table/primitive.h"

namespace perfetto::trace_redaction {

// TODO(vaage): The declaration should be moved to a public header.
class TraceRedaction {
 public:
  static base::Status Redact(const std::string& package_name,
                             protos::gen::Trace* trace);

 private:
  TraceRedaction() = default;
  ~TraceRedaction() = default;
};

base::Status TraceRedaction::Redact(const std::string& package_name,
                                    protos::gen::Trace* trace) {
  // Order matters.
  const auto primitives = {
      // FindProcessInfo must happen first - later primitives may remove the
      // package list from the trace.
      FindPackageInfo,
      DropTracePackets,
      DropFtracePackets,
      BuildTimeline,
      InflateCompactSchedInternTable,
      DeflateCompactSchedInternTable,
  };

  Context context;
  context.package_name = package_name;

  Context* context_ptr = &context;

  for (const Primitive& primitive : primitives) {
    base::Status status = primitive(context_ptr, trace);

    if (!status.ok()) {
      return status;
    }
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
