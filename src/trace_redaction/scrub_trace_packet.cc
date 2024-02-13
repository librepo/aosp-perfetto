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

#include "scrub_trace_packet.h"

namespace perfetto::trace_redaction {
// The TracePacket message has a simple structure. At its core its one sub
// message (e.g. ProcessTree) and some additional context (e.g. timestamp).
// This makes the per-packet check binary - does it contain one of the
// allow-listed messages.
base::Status ScrubTracePacket::Transform(const Context& context,
                                         std::string* packet) const {
  std::ignore = context;

  protos::pbzero::TracePacket::Decoder d(*packet);

  for (auto id : kAllowlist) {
    // The definitions use signed ints where as FindField() uses unsigned.
    if (auto f_id = static_cast<uint32_t>(id); d.FindField(f_id).valid()) {
      return base::OkStatus();
    }
  }

  packet->clear();
  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
