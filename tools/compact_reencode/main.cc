/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include <stdint.h>
#include <string>
#include <vector>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/irq.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

// Re-encodes the given trace, converting sched events to their compact
// representation.
// Note: doesn't do bundle splitting/merging, the original trace must already
// have multi-page bundles for the re-encoding to be realistic.

namespace perfetto {
namespace compact_reencode {
namespace {

void WriteToFile(const std::string& out, const char* path) {
  PERFETTO_CHECK(!unlink(path) || errno == ENOENT);
  auto out_fd = base::OpenFile(path, O_RDWR | O_CREAT, 0666);
  if (!out_fd || base::WriteAll(out_fd.get(), out.data(), out.size()) !=
                     static_cast<ssize_t>(out.size())) {
    PERFETTO_FATAL("WriteToFile");
  }
}

static void CopyField(protozero::Message* out, const protozero::Field& field) {
  using protozero::proto_utils::ProtoWireType;
  if (field.type() == ProtoWireType::kVarInt) {
    out->AppendVarInt(field.id(), field.as_uint64());
  } else if (field.type() == ProtoWireType::kLengthDelimited) {
    out->AppendBytes(field.id(), field.as_bytes().data, field.as_bytes().size);
  } else if (field.type() == ProtoWireType::kFixed32) {
    out->AppendFixed(field.id(), field.as_uint32());
  } else if (field.type() == ProtoWireType::kFixed64) {
    out->AppendFixed(field.id(), field.as_uint64());
  } else {
    PERFETTO_FATAL("unexpected wire type");
  }
}

void ReEncodeBundle(protos::pbzero::TracePacket* packet_out,
                    const uint8_t* data,
                    size_t size) {
  protos::pbzero::FtraceEventBundle::Decoder bundle(data, size);
  auto* bundle_out = packet_out->set_ftrace_events();

  if (bundle.has_lost_events())
    bundle_out->set_lost_events(bundle.lost_events());
  if (bundle.has_cpu())
    bundle_out->set_cpu(bundle.cpu());

  static constexpr size_t kMaxElements = 2560;

  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      entry_ts;
  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      entry_pid;
  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      entry_irq;
  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      entry_name_index;

  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      exit_ts;
  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      exit_pid;
  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      exit_irq;
  protozero::StackAllocated<protozero::PackedVarIntBuffer, kMaxElements>
      exit_ret;

  uint64_t last_entry_ts = 0;
  uint64_t last_exit_ts = 0;

  std::vector<std::string> string_table;
  auto intern = [&string_table](std::string str) {
    for (size_t i = 0; i < string_table.size(); i++) {
      if (str == string_table[i])
        return static_cast<uint32_t>(i);
    }
    size_t new_idx = string_table.size();
    string_table.push_back(str);
    return static_cast<uint32_t>(new_idx);
  };

  for (auto event_it = bundle.event(); event_it; ++event_it) {
    protos::pbzero::FtraceEvent::Decoder event(event_it->data(),
                                               event_it->size());
    if (!event.has_irq_handler_entry() && !event.has_irq_handler_exit()) {
      CopyField(bundle_out, *event_it);
    } else if (event.has_irq_handler_entry()) {
      entry_ts.Append(event.timestamp() - last_entry_ts);
      last_entry_ts = event.timestamp();

      protos::pbzero::IrqHandlerEntryFtraceEvent::Decoder entry(
          event.irq_handler_entry());

      auto iid = intern(entry.name().ToStdString());
      entry_name_index.Append(iid);

      entry_pid.Append(event.pid());
      entry_irq.Append(entry.irq());
    } else if (event.has_irq_handler_exit()) {
      exit_ts.Append(event.timestamp() - last_exit_ts);
      last_exit_ts = event.timestamp();

      protos::pbzero::IrqHandlerExitFtraceEvent::Decoder exit(
          event.irq_handler_exit());

      exit_pid.Append(event.pid());
      exit_irq.Append(exit.irq());
      exit_irq.Append(exit.ret());
    }
  }
  auto* compact_irq = bundle_out->set_compact_irq();

  for (const auto& s : string_table)
    compact_irq->add_intern_table(s.data(), s.size());

  compact_irq->set_entry_ts(entry_ts);
  compact_irq->set_entry_pid(entry_pid);
  compact_irq->set_entry_irq(entry_irq);
  compact_irq->set_entry_name_index(entry_name_index);

  compact_irq->set_exit_ts(exit_ts);
  compact_irq->set_exit_pid(exit_pid);
  compact_irq->set_exit_irq(exit_irq);
  compact_irq->set_exit_ret(exit_ret);
}

std::string ReEncode(const std::string& raw) {
  protos::pbzero::Trace::Decoder trace(raw);
  protozero::HeapBuffered<protos::pbzero::Trace> output;

  for (auto packet_it = trace.packet(); packet_it; ++packet_it) {
    const auto* data = packet_it->data();
    size_t size = packet_it->size();
    protozero::ProtoDecoder packet(data, size);
    protos::pbzero::TracePacket* packet_out = output->add_packet();

    for (auto field = packet.ReadField(); field.valid();
         field = packet.ReadField()) {
      if (field.id() == protos::pbzero::TracePacket::kFtraceEventsFieldNumber) {
        ReEncodeBundle(packet_out, field.data(), field.size());
      } else {
        CopyField(packet_out, field);
      }
    }
  }
  // Minor technicality: we will be a tiny bit off the real encoding since
  // we've encoded the top-level Trace & TracePacket sizes redundantly, while
  // the tracing service writes them as a minimal varint (so only a few bytes
  // off per trace packet).
  return output.SerializeAsString();
}

int Main(int argc, const char** argv) {
  if (argc < 3) {
    PERFETTO_LOG("Usage: %s input output", argv[0]);
    return 1;
  }
  const char* in_path = argv[1];
  const char* out_path = argv[2];

  std::string raw;
  if (!base::ReadFile(in_path, &raw)) {
    PERFETTO_PLOG("ReadFile");
    return 1;
  }

  std::string raw_out = ReEncode(raw);
  WriteToFile(raw_out, out_path);
  return 0;
}

}  // namespace
}  // namespace compact_reencode
}  // namespace perfetto

int main(int argc, const char** argv) {
  return perfetto::compact_reencode::Main(argc, argv);
}
