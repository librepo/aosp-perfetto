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

#include "scrub_ftrace_events.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"

#include <string>

namespace perfetto::trace_redaction {

base::Status ScrubFtraceEvents::Transform(const Context& context,
                                          std::string* packet) const {
  std::ignore = context;

  protos::pbzero::TracePacket::Decoder packet_decoder(*packet);

  if (!packet_decoder.has_ftrace_events()) {
    return base::OkStatus();
  }

  // If a packet only has an event bundle, then thats the only data it has.
  protos::pbzero::FtraceEventBundle::Decoder event_bundle_decoder(
      packet_decoder.ftrace_events());

  if (!event_bundle_decoder.has_event()) {
    return base::OkStatus();
  }

  // Field info can only be access via the pbzero proto. A trace can only be
  // editted via a gen proto. To drop ftrace events (and not the whole packet),
  // all events are dropped from the packet and selectively added back.
  protos::gen::TracePacket trace_packet;
  trace_packet.ParseFromString(*packet);

  protos::gen::FtraceEventBundle* bundle = trace_packet.mutable_ftrace_events();
  bundle->clear_event();

  for (auto event_it = event_bundle_decoder.event(); event_it; ++event_it) {
    protos::pbzero::FtraceEvent::Decoder event_decoder(*event_it);

    if (ShouldKeepEvent(std::move(event_decoder))) {
      bundle->add_event()->ParseFromString(event_it->as_std_string());
    }
  }

  packet->assign(trace_packet.SerializeAsString());

  return base::OkStatus();
}

bool ScrubFtraceEvents::ShouldKeepEvent(
    protos::pbzero::FtraceEvent::Decoder event) {
  for (auto fieldId : kAllowList) {
    // The enum value is int32_t, but the field id is uint32_t, Since the enum
    // value contains the field ids, this cast is safe.
    if (event.FindField(static_cast<uint32_t>(fieldId)).valid()) {
      return true;
    }
  }

  return false;
}

}  // namespace perfetto::trace_redaction
