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
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>

#include "perfetto/ext/base/hash.h"
#include "protos/perfetto/trace/chrome/v8.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/importers/proto/packet_sequence_state_generation.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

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

 private:
  // Keeps track of interned V8 data
  class V8SequenceState {
   public:
    V8SequenceState(V8Module* outer,
                    RefPtr<PacketSequenceStateGeneration> sequence_state);
    std::optional<tables::V8IsolateTable::Id> LookupV8Isolate(uint64_t iid);
    std::optional<tables::V8FunctionTable::Id> LookupV8Function(
        uint64_t iid,
        tables::V8IsolateTable::Id v8_isolate_id);
    std::optional<tables::V8ScriptTable::Id> LookupV8Script(
        uint64_t iid,
        tables::V8IsolateTable::Id v8_isolate_id);
    std::optional<StringId> LookupV8FunctionName(uint64_t iid);

    size_t generation_index() const {
      return sequence_state_->generation_index();
    }

   private:
    V8Module& outer_;
    // iids are valid for this generation.
    RefPtr<PacketSequenceStateGeneration> sequence_state_;
    using InterningId = uint64_t;
    std::unordered_map<InterningId, tables::V8IsolateTable::Id> isolates_;
    std::unordered_map<InterningId, tables::V8ScriptTable::Id> scripts_;
    std::unordered_map<InterningId, tables::V8FunctionTable::Id> functions_;
    std::unordered_map<InterningId, StringId> function_names_;
  };

  // The returned reference is only guaranteed to be valid until the next call
  // to this method.
  V8SequenceState& GetV8SequenceState(const TracePacketData& data);

  void ParseV8CodeCreate(
      const protos::pbzero::V8CodeCreate::Decoder& v8_code_create,
      int64_t ts,
      const TracePacketData& data);
  void ParseV8CodeMove(const protos::pbzero::V8CodeMove::Decoder& v8_code_move,
                       int64_t ts,
                       const TracePacketData& data);

  // Interned data related functions Lookup interned data.

  tables::V8IsolateTable::Id InsertV8Isolate(
      const protos::pbzero::V8Isolate::Decoder& isolate);

  tables::V8FunctionTable::Id InsertV8Function(
      const protos::pbzero::V8Function::Decoder& function,
      V8SequenceState& state,
      tables::V8IsolateTable::Id v8_isolate_id);

  tables::V8ScriptTable::Id InsertV8Script(
      const protos::pbzero::V8Script::Decoder& script,
      tables::V8IsolateTable::Id v8_isolate_id);

  StringId InternString(
      const protos::pbzero::InternedString::Decoder& interned_string);

  TraceProcessorContext* context_;

  // Used to deduplicate rows
  std::unordered_map<tables::V8FunctionTable::Row, tables::V8FunctionTable::Id>
      function_index_;

  // A V8Script is uniquely identified by its internal_script_id and its
  // v8_isolate_id.
  struct V8ScriptUid {
    struct Hash {
      size_t operator()(const V8ScriptUid& uid) const {
        return base::Hasher::Combine(uid.v8_isolate_id.value,
                                     uid.internal_script_id);
      }
    };
    bool operator==(const V8ScriptUid& other) const {
      return v8_isolate_id == other.v8_isolate_id &&
             internal_script_id == other.internal_script_id;
    }
    bool operator!=(const V8ScriptUid& other) const {
      return !(*this == other);
    }
    tables::V8IsolateTable::Id v8_isolate_id;
    int32_t internal_script_id;
  };
  // Used to deduplicate rows
  std::unordered_map<V8ScriptUid, tables::V8ScriptTable::Id, V8ScriptUid::Hash>
      scripts_index_;

  // A V8Isolate is uniquely identified by its upid and its isolate_id.
  struct IsolateUid {
    struct Hash {
      size_t operator()(const IsolateUid& uid) const {
        return base::Hasher::Combine(uid.upid, uid.isolate_id);
      }
    };
    bool operator==(const IsolateUid& other) const {
      return upid == other.upid && isolate_id == other.isolate_id;
    }
    bool operator!=(const IsolateUid& other) const { return !(*this == other); }
    UniquePid upid;
    int32_t isolate_id;
  };

  // Used to deduplicate rows
  std::unordered_map<IsolateUid, tables::V8IsolateTable::Id, IsolateUid::Hash>
      isolate_index_;

  // Keeps track of the latest seen V8SequenceState. Will be reset if we see a
  // different generation_index.
  std::unique_ptr<V8SequenceState> latest_v8_sequence_state_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_MODULE_H_
