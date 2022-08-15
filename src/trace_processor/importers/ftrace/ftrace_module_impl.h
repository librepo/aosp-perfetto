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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_FTRACE_MODULE_IMPL_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_FTRACE_MODULE_IMPL_H_

#include "perfetto/base/build_config.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/importers/ftrace/ftrace_module.h"
#include "src/trace_processor/importers/ftrace/ftrace_parser.h"
#include "src/trace_processor/importers/ftrace/ftrace_tokenizer.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"

namespace perfetto {
namespace trace_processor {

class TraceBlobView;

class FtraceModuleImpl : public FtraceModule {
 public:
  FtraceModuleImpl(TraceProcessorContext* context);

  ModuleResult TokenizePacket(
      const protos::pbzero::TracePacket::Decoder& decoder,
      TraceBlobView* packet,
      int64_t packet_timestamp,
      PacketSequenceState* state,
      uint32_t field_id) override;

  void ParsePacket(const protos::pbzero::TracePacket_Decoder&,
                   int64_t ts,
                   const TracePacketData&,
                   uint32_t /*field_id*/) override;
  void ParsePacket(const protos::pbzero::TracePacket_Decoder&,
                   int64_t ts,
                   const FtraceEventData&,
                   uint32_t /*field_id*/) override;
  void ParsePacket(const protos::pbzero::TracePacket_Decoder&,
                   int64_t ts,
                   std::string,
                   uint32_t /*field_id*/) override;
  void ParsePacket(const protos::pbzero::TracePacket_Decoder&,
                   int64_t ts,
                   const FuchsiaRecord&,
                   uint32_t /*field_id*/) override;
  void ParsePacket(const protos::pbzero::TracePacket_Decoder&,
                   int64_t ts,
                   const TrackEventData&,
                   uint32_t /*field_id*/) override;
  void ParsePacket(const protos::pbzero::TracePacket_Decoder&,
                   int64_t ts,
                   const SystraceLine&,
                   uint32_t /*field_id*/) override;

  void ParseFtracePacket(uint32_t cpu,
                         int64_t ts,
                         const FtraceEventData& data) override {
    ParseFtracePacketImpl(cpu, ts, std::move(data));
  }

  void ParseFtracePacket(uint32_t cpu,
                         int64_t ts,
                         const InlineSchedSwitch& data) override {
    ParseFtracePacketImpl(cpu, ts, data);
  }

  void ParseFtracePacket(uint32_t cpu,
                         int64_t ts,
                         const InlineSchedWaking& data) override {
    ParseFtracePacketImpl(cpu, ts, data);
  }

 private:
  template <typename T>
  void ParseFtracePacketImpl(uint32_t cpu, int64_t ts, const T& data) {
    util::Status res = parser_.ParseFtraceEvent(cpu, ts, data);
    if (!res.ok()) {
      PERFETTO_ELOG("%s", res.message().c_str());
    }
  }

  void ParsePacketImpl(const protos::pbzero::TracePacket_Decoder& decoder,
                       uint32_t field_id);

  FtraceTokenizer tokenizer_;
  FtraceParser parser_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_FTRACE_MODULE_IMPL_H_
