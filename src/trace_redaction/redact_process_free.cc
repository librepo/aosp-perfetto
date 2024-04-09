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

#include "src/trace_redaction/redact_process_free.h"

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/trace_redaction/proto_util.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"

namespace perfetto::trace_redaction {

void RedactProcessFree::Redact(const Context&,
                               const protos::pbzero::FtraceEvent::Decoder&,
                               protozero::ConstBytes bytes,
                               protozero::Message* message) const {
  protozero::ProtoDecoder free_event(bytes);

  for (auto field = free_event.ReadField(); field.valid();
       field = free_event.ReadField()) {
    if (field.id() !=
        protos::pbzero::SchedProcessFreeFtraceEvent::kCommFieldNumber) {
      proto_util::AppendField(field, message);
    }
  }
}

}  // namespace perfetto::trace_redaction
