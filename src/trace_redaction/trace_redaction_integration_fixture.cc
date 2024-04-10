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

#include "src/trace_redaction/trace_redaction_integration_fixture.h"

#include "perfetto/ext/base/file_utils.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "src/base/test/utils.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"

namespace perfetto::trace_redaction {

TraceRedactionIntegrationFixure::TraceRedactionIntegrationFixure() {
  src_trace_ =
      base::GetTestDataPath("test/data/trace-redaction-general.pftrace");
  dest_trace_ = tmp_dir_.AbsolutePath("dst.pftrace");
}

base::Status TraceRedactionIntegrationFixure::Redact() {
  auto status = trace_redactor_.Redact(src_trace_, dest_trace_, &context_);

  if (status.ok()) {
    tmp_dir_.TrackFile("dst.pftrace");
  }

  return status;
}

base::StatusOr<std::string> TraceRedactionIntegrationFixure::LoadOriginal()
    const {
  return ReadRawTrace(src_trace_);
}

base::StatusOr<std::string> TraceRedactionIntegrationFixure::LoadRedacted()
    const {
  return ReadRawTrace(dest_trace_);
}

std::vector<protozero::Field> TraceRedactionIntegrationFixure::FindFtraceEvents(
    const std::string& bytes,
    int32_t event_id) const {
  std::vector<protozero::Field> found_fields;

  protos::pbzero::Trace::Decoder trace_decoder(bytes);

  // FindField needs a unsigned value, but the constants are signed.
  auto u_event_id = static_cast<uint32_t>(event_id);

  for (auto packet = trace_decoder.packet(); packet; ++packet) {
    protos::pbzero::TracePacket::Decoder packet_decoder(*packet);

    if (!packet_decoder.has_ftrace_events()) {
      continue;
    }

    protos::pbzero::FtraceEventBundle::Decoder ftrace_events_decoder(
        packet_decoder.ftrace_events());

    for (auto event = ftrace_events_decoder.event(); event; ++event) {
      // protos::pbzero::FtraceEvent::Decoder
      protozero::ProtoDecoder event_decoder(*event);

      auto field = event_decoder.FindField(u_event_id);

      if (field.valid()) {
        found_fields.push_back(field);
      }
    }
  }

  return found_fields;
}

base::StatusOr<std::string> TraceRedactionIntegrationFixure::ReadRawTrace(
    const std::string& path) const {
  std::string redacted_buffer;

  if (base::ReadFile(path, &redacted_buffer)) {
    return redacted_buffer;
  }

  return base::ErrStatus("Failed to read %s", path.c_str());
}

}  // namespace perfetto::trace_redaction
