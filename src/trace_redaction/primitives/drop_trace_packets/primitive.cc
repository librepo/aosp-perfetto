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

#include "primitive.h"

#include <tuple>

#include "../../framework/context.h"
#include "../../framework/primitive.h"
#include "packet_filter.h"
#include "perfetto/base/status.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

using Trace_Decoder = protos::pbzero::Trace_Decoder;
using TracePacket_Decoder = protos::pbzero::TracePacket_Decoder;

}  // namespace

base::Status DropTracePackets(Context* context, std::string* raw_buffer) {
  std::ignore = context;

  Trace_Decoder trace_decoder(*raw_buffer);

  // std::string initialized to size 0 (no memory allocated). Resize to match
  // the original buffer. This primitive only drops data, so the buffer will
  // not exceed the original buffer size.
  std::string new_raw_buffer;
  new_raw_buffer.reserve(raw_buffer->size());

  for (auto tpit = trace_decoder.packet(); tpit; ++tpit) {
    TracePacket_Decoder trace_packet_decoder(tpit->as_bytes());

    if (ShouldIncludePacket(trace_packet_decoder)) {
      auto buffer = tpit->as_string();
      new_raw_buffer.insert(new_raw_buffer.size(), buffer.data, buffer.size);
    }
  }

  raw_buffer->swap(new_raw_buffer);

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
