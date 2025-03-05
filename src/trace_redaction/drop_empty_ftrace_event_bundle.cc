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

#include "src/trace_redaction/drop_empty_ftrace_event_bundle.h"

#include <string>

#include "perfetto/base/status.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "src/trace_redaction/proto_util.h"
#include "src/trace_redaction/trace_redaction_framework.h"

namespace perfetto::trace_redaction {
namespace {

bool IsFtraceEventBundleEmpty(protozero::ConstBytes bytes) {
  protozero::ProtoDecoder decoder(bytes);

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    switch (field.id()) {
      // DropEmptyFtraceEvents will remove ftrace events. If the bundle only
      // contained ftrace events, then the bundle will be empty.
      case protos::pbzero::FtraceEventBundle::kEventFieldNumber:
        return false;

      // Compact encoding of a batch of scheduling events. See
      // ftrace_evemt_bundle.proto for detailed.
      case protos::pbzero::FtraceEventBundle::kCompactSchedFieldNumber:
        return false;
    }
  }

  return true;
}

}  // namespace

base::Status DropEmptyFtraceEventBundle::Transform(const Context& _,
                                                   std::string* packet) const {
  protozero::ProtoDecoder decoder(*packet);
  protozero::HeapBuffered<protos::pbzero::TracePacket> packet_message;

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    // Skip empty event bundles.
    auto isBundle =
        field.id() == protos::pbzero::TracePacket::kFtraceEventsFieldNumber;

    if (isBundle && IsFtraceEventBundleEmpty(field.as_bytes())) {
      continue;
    }

    proto_util::AppendField(field, packet_message.get());
  }

  packet->assign(packet_message.SerializeAsString());
  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
