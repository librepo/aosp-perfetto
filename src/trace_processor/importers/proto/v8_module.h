/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_MODULE_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_MODULE_H_

#include <cstdint>
#include <optional>
#include <unordered_map>

#include "perfetto/ext/base/hash.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/trace_processor_storage.h"
#include "protos/perfetto/trace/chrome/v8.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/importers/proto/packet_sequence_state_generation.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

template <>
struct std::hash<::perfetto::trace_processor::tables::V8IsolateTable::Row> {
  using argument_type =
      ::perfetto::trace_processor::tables::V8IsolateTable::Row;
  using result_type = size_t;

  result_type operator()(const argument_type& r) const {
    return std::hash<uint32_t>{}(r.upid);
  }
};

namespace perfetto {
namespace trace_processor {

class V8Module : public ProtoImporterModule {
 public:
  explicit V8Module(TraceProcessorContext* context);

  ~V8Module() override;

  ModuleResult TokenizePacket(
      const protos::pbzero::TracePacket::Decoder& decoder,
      TraceBlobView* packet,
      int64_t packet_timestamp,
      PacketSequenceState* state,
      uint32_t field_id) override;

  void ParseTracePacketData(const protos::pbzero::TracePacket::Decoder&,
                            int64_t ts,
                            const TracePacketData& packet_data,
                            uint32_t field_id) override;

  void NotifyEndOfFile() override;

 private:
  StringId GetV8HeapModuleName();

  void ParseV8Event(const protos::pbzero::V8Event::Decoder& event,
                    int64_t ts,
                    const TracePacketData& data);
  void ParseCodeLoad(const protos::pbzero::V8CodeLoad::Decoder& code_load,
                     int64_t ts,
                     const TracePacketData& data);

  std::optional<tables::V8IsolateTable::Id> LookupIsolate(
      const TracePacketData& data,
      uint64_t iid);
  std::optional<StringId> LookupV8FunctionName(const TracePacketData& data,
                                               uint64_t iid);
  std::optional<tables::V8ScriptTable::Id> LookupScript(
      const TracePacketData& data,
      uint64_t iid);

  tables::V8CodeTable::RowReference InsertV8Code(
      const protos::pbzero::V8Code::Decoder& code,
      int64_t ts,
      std::optional<tables::V8FunctionTable::Id> v8_function_id);

  tables::V8FunctionTable::Id InsertV8Function(
      const protos::pbzero::V8Function::Decoder& function,
      const TracePacketData& data);

  tables::V8ScriptTable::Id InsertV8Script(
      const protos::pbzero::V8Script::Decoder& script);
  tables::StackProfileMappingTable::Id InsertCodeRangeMapping(
      const protos::pbzero::V8CodeRange::Decoder& code_range);

  TraceProcessorContext* context_;

  struct V8Script {
    struct Hash {
      size_t operator()(const V8Script& s) const {
        base::Hasher hasher;
        hasher.Update(s.name.raw_id());
        return static_cast<size_t>(hasher.digest());
      }
    };
    bool operator==(const V8Script& other) const { return name == other.name; }
    StringId name;
  };
  std::unordered_map<V8Script, tables::V8ScriptTable::Id, V8Script::Hash>
      scripts_;

  struct SequenceState {
    std::unordered_map<uint64_t, tables::V8IsolateTable::Id> isolate_ids_;
  };
  std::unordered_map<PacketSequenceState*, SequenceState> seq_state_map_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_MODULE_H_
