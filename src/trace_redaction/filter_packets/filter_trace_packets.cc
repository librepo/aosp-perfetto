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

#include "filter_trace_packets.h"

#include "../framework/framework.h"

namespace perfetto::trace_redaction {

base::Status FilterTracePackets::Invoke(const Context& context,
                                        std::string* packet_buffer) const {
  protos::pbzero::TracePacket_Decoder packet_decoder(*packet_buffer);

  for (const auto fieldId : context.packet_allow_list) {
    if (packet_decoder.FindField(fieldId).valid()) {
      return base::OkStatus();
    }
  }

  // If execution get's here, it means the type was not found in
  // `context.packet_allow_list`. To remove the packet, clear the buffer.
  packet_buffer->clear();
  return base::OkStatus();
};

}  // namespace perfetto::trace_redaction
