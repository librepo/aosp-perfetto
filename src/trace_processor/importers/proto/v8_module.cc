/*
 * Copyright (C) 2022 The Android Open Source Project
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
#include "src/trace_processor/importers/proto/v8_module.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "protos/perfetto/trace/chrome/v8.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/importers/proto/v8_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <memory>
#include <optional>

namespace perfetto {
namespace trace_processor {
namespace {

using ::perfetto::protos::pbzero::InternedData;
using ::perfetto::protos::pbzero::TracePacket;

using V8CodeCreateProto = ::perfetto::protos::pbzero::V8CodeCreate;
using V8FunctionProto = ::perfetto::protos::pbzero::V8Function;
using V8IsolateProto = ::perfetto::protos::pbzero::V8Isolate;
using V8ScriptProto = ::perfetto::protos::pbzero::V8Script;

const char* KindToString(V8CodeCreateProto::Kind kind) {
  switch (kind) {
    case V8CodeCreateProto::KIND_UNKNOWN:
      return "UNKNOWN";
    case V8CodeCreateProto::KIND_BYTECODE_HANDLER:
      return "BYTECODE_HANDLER";
    case V8CodeCreateProto::KIND_FOR_TESTING:
      return "FOR_TESTING";
    case V8CodeCreateProto::KIND_BUILTIN:
      return "BUILTIN";
    case V8CodeCreateProto::KIND_REGEXP:
      return "REGEXP";
    case V8CodeCreateProto::KIND_WASM_FUNCTION:
      return "WASM_FUNCTION";
    case V8CodeCreateProto::KIND_WASM_TO_CAPI_FUNCTION:
      return "WASM_TO_CAPI_FUNCTION";
    case V8CodeCreateProto::KIND_WASM_TO_JS_FUNCTION:
      return "WASM_TO_JS_FUNCTION";
    case V8CodeCreateProto::KIND_JS_TO_WASM_FUNCTION:
      return "JS_TO_WASM_FUNCTION";
    case V8CodeCreateProto::KIND_JS_TO_JS_FUNCTION:
      return "JS_TO_JS_FUNCTION";
    case V8CodeCreateProto::KIND_C_WASM_ENTRY:
      return "C_WASM_ENTRY";
    case V8CodeCreateProto::KIND_INTERPRETED_FUNCTION:
      return "INTERPRETED_FUNCTION";
    case V8CodeCreateProto::KIND_BASELINE:
      return "BASELINE";
    case V8CodeCreateProto::KIND_MAGLEV:
      return "MAGLEV";
    case V8CodeCreateProto::KIND_TURBOFAN:
      return "TURBOFAN";
  }
  return "UNKNOWN";
}

}  // namespace

V8Module::V8Module(TraceProcessorContext* context) : context_(context) {
  RegisterForField(TracePacket::kV8CodeCreateFieldNumber, context);
}

V8Module::~V8Module() = default;

ModuleResult V8Module::TokenizePacket(const TracePacket::Decoder&,
                                      TraceBlobView* /*packet*/,
                                      int64_t /*packet_timestamp*/,
                                      PacketSequenceState* /*state*/,
                                      uint32_t /*field_id*/) {
  return ModuleResult::Ignored();
}

void V8Module::ParseTracePacketData(const TracePacket::Decoder& decoder,
                                    int64_t ts,
                                    const TracePacketData& data,
                                    uint32_t field_id) {
  if (field_id == TracePacket::kV8CodeCreateFieldNumber) {
    V8CodeCreateProto::Decoder create(decoder.v8_code_create().data,
                                      decoder.v8_code_create().size);
    ParseV8CodeCreate(create, ts, data);
  }
}

void V8Module::ParseV8CodeCreate(
    const V8CodeCreateProto::Decoder& v8_code_proto,
    int64_t ts,
    const TracePacketData& data) {
  std::shared_ptr<V8SequenceState> state = GetV8SequenceState(data);
  auto v8_isolate_id = state->LookupV8Isolate(v8_code_proto.isolate_iid());
  if (!v8_isolate_id) {
    // TODO(carlscab): Log error
    return;
  }

  tables::V8CodeTable::Row v8_code_row;
  v8_code_row.v8_isolate_id = *v8_isolate_id;
  v8_code_row.create_ts = ts;
  v8_code_row.delete_ts = std::nullopt;
  v8_code_row.kind = context_->storage->InternString(
      KindToString(V8CodeCreateProto::Kind(v8_code_proto.kind())));
  v8_code_row.v8_function_id =
      state->LookupV8Function(v8_code_proto.function_iid(), *v8_isolate_id);

  tables::V8CodeTable::RowReference v8_code =
      context_->storage->mutable_v8_code_table()
          ->Insert(v8_code_row)
          .row_reference;

  tables::V8InstructionStreamTable::Row v8_instructions_stream_row;
  v8_instructions_stream_row.v8_code_id = v8_code.id();
  v8_instructions_stream_row.create_ts = ts;
  v8_instructions_stream_row.delete_ts = std::nullopt;
  v8_instructions_stream_row.instruction_start =
      static_cast<int64_t>(v8_code_proto.instruction_start());
  v8_instructions_stream_row.instruction_size =
      static_cast<int64_t>(v8_code_proto.instruction_size_bytes());
  v8_instructions_stream_row.instructions = std::nullopt;
  tables::V8InstructionStreamTable::RowReference v8_instructions_stream =
      context_->storage->mutable_v8_instruction_stream_table()
          ->Insert(v8_instructions_stream_row)
          .row_reference;

  context_->v8_tracker->OnCodeCreate(ts, v8_instructions_stream);
}

void V8Module::ParseV8CodeMove(
    const protos::pbzero::V8CodeMove::Decoder& v8_code_move,
    int64_t ts,
    const TracePacketData& data) {
  auto v8_isolate_id =
      GetV8SequenceState(data)->LookupV8Isolate(v8_code_move.isolate_iid());
  if (!v8_isolate_id) {
    return;
  }

  context_->v8_tracker->OnCodeMove(
      ts,
      context_->storage->v8_isolate_table().FindById(*v8_isolate_id).value(),
      v8_code_move);
}

tables::V8IsolateTable::Id V8Module::InsertV8Isolate(
    const V8IsolateProto::Decoder& isolate) {
  IsolateUid isolate_uid{
      context_->process_tracker->GetOrCreateProcess(isolate.pid()),
      isolate.isolate_id()};

  if (auto it = isolate_index_.find(isolate_uid); it != isolate_index_.end()) {
    return it->second;
  }

  V8IsolateProto::CodeRange::Decoder code_range(isolate.code_range().data,
                                                isolate.code_range().size);

  tables::V8IsolateTable::Row row;
  row.upid = isolate_uid.upid;
  row.embedded_blob_code_start_address =
      static_cast<int64_t>(isolate.embedded_blob_code_start_address());
  row.embedded_blob_code_size =
      static_cast<int64_t>(isolate.embedded_blob_code_size());
  row.code_range_base_address = static_cast<int64_t>(code_range.base_address());
  row.code_range_size = static_cast<int64_t>(code_range.size());
  row.embedded_blob_code_copy_start_address =
      static_cast<int64_t>(code_range.embedded_blob_code_copy_start_address());

  auto v8_isolate_id =
      context_->storage->mutable_v8_isolate_table()->Insert(row).id;

  isolate_index_.emplace(isolate_uid, v8_isolate_id);

  return v8_isolate_id;
}

tables::V8ScriptTable::Id V8Module::InsertV8Script(
    const V8ScriptProto::Decoder& script,
    tables::V8IsolateTable::Id v8_isolate_id) {
  V8ScriptUid uid{v8_isolate_id, script.script_id()};
  auto it = scripts_index_.find(uid);
  if (it != scripts_index_.end()) {
    return it->second;
  }

  tables::V8ScriptTable::Row row;
  row.v8_isolate_id = v8_isolate_id;
  row.internal_script_id = script.script_id();
  row.name = context_->storage->InternString(script.name());
  row.source = context_->storage->InternString(
      {reinterpret_cast<const char*>(script.source().data),
       script.source().size});

  return scripts_index_
      .emplace(uid,
               context_->storage->mutable_v8_script_table()->Insert(row).id)
      .first->second;
}

std::shared_ptr<V8Module::V8SequenceState> V8Module::GetV8SequenceState(
    const TracePacketData& data) {
  if (!latest_v8_sequence_state_ ||
      latest_v8_sequence_state_->generation_index() ==
          data.sequence_state->generation_index()) {
    latest_v8_sequence_state_ =
        std::make_unique<V8SequenceState>(this, data.sequence_state);
  }
  return latest_v8_sequence_state_;
}

V8Module::V8SequenceState::V8SequenceState(
    V8Module* outer,
    RefPtr<PacketSequenceStateGeneration> sequence_state)
    : outer_(*outer), sequence_state_(std::move(sequence_state)) {
  PERFETTO_CHECK(outer);
  PERFETTO_CHECK(sequence_state_);
}

std::optional<tables::V8IsolateTable::Id>
V8Module::V8SequenceState::LookupV8Isolate(uint64_t iid) {
  if (auto it = isolates_.find(iid); it != isolates_.end()) {
    return it->second;
  }

  auto* isolate = sequence_state_->LookupInternedMessage<
      InternedData::kV8IsolateFieldNumber, V8IsolateProto>(iid);
  if (!isolate) {
    return std::nullopt;
  }

  auto v8_isolate_id = outer_.InsertV8Isolate(*isolate);
  isolates_.emplace(iid, v8_isolate_id);
  return v8_isolate_id;
}

tables::V8FunctionTable::Id V8Module::InsertV8Function(
    const protos::pbzero::V8Function::Decoder& function,
    V8SequenceState& state,
    tables::V8IsolateTable::Id v8_isolate_id) {
  auto name = state.LookupV8FunctionName(function.name_iid());

  tables::V8FunctionTable::Row row;
  row.name = name ? *name : context_->storage->InternString("");
  row.v8_script_id = state.LookupV8Script(function.script_iid(), v8_isolate_id);
  row.line = function.line_num() == 0 ? std::nullopt
                                      : std::make_optional(function.line_num());
  row.column = function.column_num() == 0
                   ? std::nullopt
                   : std::make_optional(function.column_num());

  auto it = function_index_.find(row);
  if (it == function_index_.end()) {
    it = function_index_
             .emplace(
                 row,
                 context_->storage->mutable_v8_function_table()->Insert(row).id)
             .first;
  }

  return it->second;
}

StringId V8Module::InternString(
    const protos::pbzero::InternedString::Decoder& interned_string) {
  return context_->storage->InternString(base::StringView(
      reinterpret_cast<const char*>(interned_string.str().data),
      interned_string.str().size));
}

std::optional<tables::V8FunctionTable::Id>
V8Module::V8SequenceState::LookupV8Function(
    uint64_t iid,
    tables::V8IsolateTable::Id v8_isolate_id) {
  if (iid == 0) {
    return std::nullopt;
  }
  if (auto it = functions_.find(iid); it != functions_.end()) {
    return it->second;
  }

  auto* v8_function = sequence_state_->LookupInternedMessage<
      InternedData::kV8FunctionFieldNumber, V8FunctionProto>(iid);
  if (!v8_function) {
    return std::nullopt;
  }

  auto v8_funciton_id =
      outer_.InsertV8Function(*v8_function, *this, v8_isolate_id);

  functions_.emplace(iid, v8_funciton_id);
  return v8_funciton_id;
}

std::optional<StringId> V8Module::V8SequenceState::LookupV8FunctionName(
    uint64_t iid) {
  if (iid == 0) {
    return std::nullopt;
  }

  auto* interned_string = sequence_state_->LookupInternedMessage<
      InternedData::kV8FunctionNameFieldNumber, protos::pbzero::InternedString>(
      iid);

  if (!interned_string) {
    return std::nullopt;
  }

  StringId string_id = outer_.InternString(*interned_string);
  function_names_.emplace(iid, string_id);
  return string_id;
}
std::optional<tables::V8ScriptTable::Id>
V8Module::V8SequenceState::LookupV8Script(
    uint64_t iid,
    tables::V8IsolateTable::Id v8_isolate_id) {
  if (iid == 0) {
    return std::nullopt;
  }
  if (auto it = scripts_.find(iid); it != scripts_.end()) {
    return it->second;
  }
  auto* script =
      sequence_state_->LookupInternedMessage<InternedData::kV8ScriptFieldNumber,
                                             V8ScriptProto>(iid);
  if (!script) {
    return std::nullopt;
  }

  auto v8_script_id = outer_.InsertV8Script(*script, v8_isolate_id);

  scripts_.emplace(iid, v8_script_id);

  return v8_script_id;
}

}  // namespace trace_processor
}  // namespace perfetto
