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
#include "src/trace_processor/importers/proto/v8_module.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "protos/perfetto/trace/chrome/v8.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <memory>
#include <optional>

namespace perfetto {
namespace trace_processor {
namespace {
::protozero::ConstBytes ToConstBytes(const TraceBlobView& view) {
  return {view.data(), view.size()};
}

::protozero::ConstChars ToConstChars(const TraceBlobView& view) {
  return {reinterpret_cast<const char*>(view.data()), view.size()};
}

::protozero::ConstChars ToConstChars(::protozero::ConstBytes bytes) {
  return {reinterpret_cast<const char*>(bytes.data), bytes.size};
}

using ::perfetto::protos::pbzero::InternedData;
using ::perfetto::protos::pbzero::TracePacket;

using V8CodeCreateProto = ::perfetto::protos::pbzero::V8CodeCreate;
using V8FunctionProto = ::perfetto::protos::pbzero::V8Function;
using V8IsolateProto = ::perfetto::protos::pbzero::V8Isolate;
using V8ScriptProto = ::perfetto::protos::pbzero::V8Script;

base::StringView CodeKindToString(int32_t kind) {
  if (kind < protos::pbzero::V8CodeCreate_Kind_MIN ||
      kind > protos::pbzero::V8CodeCreate_Kind_MAX) {
    return "UNKNOWN";
  }
  base::StringView name =
      V8CodeCreateProto::Kind_Name(V8CodeCreateProto::Kind(kind));
  // Remove the "KIND_" prefix
  return name.substr(5);
}

base::StringView FunctionKindToString(int32_t kind) {
  if (kind < protos::pbzero::V8Function_Kind_MIN ||
      kind > protos::pbzero::V8Function_Kind_MAX) {
    return "UNKNOWN";
  }
  base::StringView name =
      V8FunctionProto::Kind_Name(V8FunctionProto::Kind(kind));
  // Remove the "KIND_" prefix
  return name.substr(5);
}

base::StringView ScriptKindToString(int32_t kind) {
  if (kind < protos::pbzero::V8Script_Kind_MIN ||
      kind > protos::pbzero::V8Script_Kind_MAX) {
    return "UNKNOWN";
  }
  base::StringView name = V8ScriptProto::Kind_Name(V8ScriptProto::Kind(kind));
  // Remove the "KIND_" prefix
  return name.substr(5);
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
    ParseV8CodeCreate(decoder.v8_code_create(), ts, data);
  }
}

void V8Module::ParseV8CodeCreate(::protozero::ConstBytes bytes,
                                 int64_t ts,
                                 const TracePacketData& data) {
  V8CodeCreateProto::Decoder v8_code_proto(bytes);
  V8SequenceState& state = GetV8SequenceState(data);
  auto v8_isolate_id = state.LookupV8Isolate(v8_code_proto.isolate_iid());
  if (!v8_isolate_id) {
    return;
  }

  auto v8_function_id =
      state.LookupV8Function(v8_code_proto.function_iid(), *v8_isolate_id);
  if (!v8_function_id) {
    return;
  }

  tables::V8CodeTable::Row v8_code_row;
  v8_code_row.v8_isolate_id = *v8_isolate_id;
  v8_code_row.create_ts = ts;
  v8_code_row.delete_ts = std::nullopt;
  v8_code_row.kind = context_->storage->InternString(
      CodeKindToString(V8CodeCreateProto::Kind(v8_code_proto.kind())));
  v8_code_row.v8_function_id = *v8_function_id;

  tables::V8CodeTable::Id v8_code_id =
      context_->storage->mutable_v8_code_table()->Insert(v8_code_row).id;

  tables::V8InstructionStreamTable::Row v8_instructions_stream_row;
  v8_instructions_stream_row.v8_code_id = v8_code_id;
  v8_instructions_stream_row.create_ts = ts;
  v8_instructions_stream_row.delete_ts = std::nullopt;
  v8_instructions_stream_row.instruction_start =
      static_cast<int64_t>(v8_code_proto.instruction_start());
  v8_instructions_stream_row.instruction_size =
      static_cast<int64_t>(v8_code_proto.instruction_size_bytes());
  v8_instructions_stream_row.instructions = std::nullopt;

  context_->storage->mutable_v8_instruction_stream_table()->Insert(
      v8_instructions_stream_row);
}

void V8Module::ParseV8CodeMove(::protozero::ConstBytes bytes,
                               int64_t,
                               const TracePacketData& data) {
  protos::pbzero::V8CodeMove::Decoder v8_code_move_proto(bytes);
  auto v8_isolate_id = GetV8SequenceState(data).LookupV8Isolate(
      v8_code_move_proto.isolate_iid());
  if (!v8_isolate_id) {
    return;
  }

  // TODO(carlscab): Implement
}

tables::V8IsolateTable::Id V8Module::InternV8Isolate(
    ::protozero::ConstBytes bytes) {
  V8IsolateProto::Decoder isolate_proto(bytes);
  IsolateUid isolate_uid{
      context_->process_tracker->GetOrCreateProcess(isolate_proto.pid()),
      isolate_proto.isolate_id()};

  if (auto it = isolate_index_.find(isolate_uid); it != isolate_index_.end()) {
    return it->second;
  }

  V8IsolateProto::CodeRange::Decoder code_range(isolate_proto.code_range());

  tables::V8IsolateTable::Row row;
  row.upid = isolate_uid.upid;
  row.embedded_blob_code_start_address =
      static_cast<int64_t>(isolate_proto.embedded_blob_code_start_address());
  row.embedded_blob_code_size =
      static_cast<int64_t>(isolate_proto.embedded_blob_code_size());
  row.code_range_base_address = static_cast<int64_t>(code_range.base_address());
  row.code_range_size = static_cast<int64_t>(code_range.size());
  row.embedded_blob_code_copy_start_address =
      static_cast<int64_t>(code_range.embedded_blob_code_copy_start_address());

  auto v8_isolate_id =
      context_->storage->mutable_v8_isolate_table()->Insert(row).id;

  isolate_index_.emplace(isolate_uid, v8_isolate_id);

  return v8_isolate_id;
}

tables::V8ScriptTable::Id V8Module::InternV8Script(
    ::protozero::ConstBytes bytes,
    tables::V8IsolateTable::Id v8_isolate_id) {
  V8ScriptProto::Decoder script_proto(bytes);
  V8ScriptUid uid{v8_isolate_id, script_proto.script_id()};
  auto it = scripts_index_.find(uid);
  if (it != scripts_index_.end()) {
    return it->second;
  }

  tables::V8ScriptTable::Row row;
  row.v8_isolate_id = v8_isolate_id;
  row.internal_script_id = script_proto.script_id();
  row.name = context_->storage->InternString(script_proto.name());
  row.kind =
      context_->storage->InternString(ScriptKindToString(script_proto.kind()));
  row.source =
      context_->storage->InternString(ToConstChars(script_proto.source()));

  return scripts_index_
      .emplace(uid,
               context_->storage->mutable_v8_script_table()->Insert(row).id)
      .first->second;
}

V8Module::V8SequenceState& V8Module::GetV8SequenceState(
    const TracePacketData& data) {
  if (!latest_v8_sequence_state_ ||
      latest_v8_sequence_state_->generation_index() !=
          data.sequence_state->generation_index()) {
    latest_v8_sequence_state_ =
        std::make_unique<V8SequenceState>(this, data.sequence_state);
  }
  return *latest_v8_sequence_state_;
}

V8Module::V8SequenceState::V8SequenceState(
    V8Module* outer,
    RefPtr<PacketSequenceStateGeneration> sequence_state)
    : outer_(*outer), sequence_state_(std::move(sequence_state)) {
  PERFETTO_CHECK(outer);
  PERFETTO_CHECK(sequence_state_);
}

base::StatusOr<tables::V8FunctionTable::Id> V8Module::InternV8Function(
    ::protozero::ConstBytes bytes,
    V8SequenceState& state,
    tables::V8IsolateTable::Id v8_isolate_id) {
  V8FunctionProto::Decoder function_proto(bytes);

  auto name = state.LookupV8FunctionName(function_proto.name_iid());
  if (!name) {
    return base::ErrStatus("Interned V8Function lookup failed");
  }

  auto v8_script_id =
      state.LookupV8Script(function_proto.script_iid(), v8_isolate_id);
  if (!v8_script_id) {
    return base::ErrStatus("Interned V8Script lookup failed");
  }

  tables::V8FunctionTable::Row row;
  row.name = *name;
  row.kind = context_->storage->InternString(
      FunctionKindToString(function_proto.kind()));
  row.v8_script_id = *v8_script_id;
  row.line = function_proto.line_num() == 0
                 ? std::nullopt
                 : std::make_optional(function_proto.line_num());
  row.column = function_proto.column_num() == 0
                   ? std::nullopt
                   : std::make_optional(function_proto.column_num());

  auto it = function_index_.find(row);
  if (it == function_index_.end()) {
    tables::V8FunctionTable::Id v8_function_id =
        context_->storage->mutable_v8_function_table()->Insert(row).id;
    it = function_index_.emplace(row, v8_function_id).first;
  }

  return it->second;
}

std::optional<tables::V8IsolateTable::Id>
V8Module::V8SequenceState::LookupV8Isolate(uint64_t iid) {
  if (auto* id = isolates_.Find(iid); id != nullptr) {
    return *id;
  }

  auto* view = sequence_state_->GetInternedMessageView(
      InternedData::kV8IsolateFieldNumber, iid);
  if (!view) {
    outer_.context_->storage->IncrementStats(stats::v8_intern_errors);
    return std::nullopt;
  }

  auto v8_isolate_id = outer_.InternV8Isolate(ToConstBytes(view->message()));
  isolates_.Insert(iid, v8_isolate_id);
  return v8_isolate_id;
}

std::optional<tables::V8FunctionTable::Id>
V8Module::V8SequenceState::LookupV8Function(
    uint64_t iid,
    tables::V8IsolateTable::Id v8_isolate_id) {
  if (iid == 0) {
    return std::nullopt;
  }
  if (auto* id = functions_.Find(iid); id != nullptr) {
    return *id;
  }

  auto* view = sequence_state_->GetInternedMessageView(
      InternedData::kV8FunctionFieldNumber, iid);
  if (!view) {
    outer_.context_->storage->IncrementStats(stats::v8_intern_errors);
    return std::nullopt;
  }

  auto v8_function_id = outer_.InternV8Function(ToConstBytes(view->message()),
                                                *this, v8_isolate_id);

  functions_.Insert(iid, *v8_function_id);
  return *v8_function_id;
}

std::optional<StringId> V8Module::V8SequenceState::LookupV8FunctionName(
    uint64_t iid) {
  if (iid == 0) {
    return std::nullopt;
  }

  auto* view = sequence_state_->GetInternedMessageView(
      InternedData::kV8FunctionNameFieldNumber, iid);

  if (!view) {
    outer_.context_->storage->IncrementStats(stats::v8_intern_errors);
    return std::nullopt;
  }

  StringId string_id =
      outer_.context_->storage->InternString(ToConstChars(view->message()));
  function_names_.Insert(iid, string_id);
  return string_id;
}

std::optional<tables::V8ScriptTable::Id>
V8Module::V8SequenceState::LookupV8Script(
    uint64_t iid,
    tables::V8IsolateTable::Id v8_isolate_id) {
  if (iid == 0) {
    return std::nullopt;
  }
  if (auto* id = scripts_.Find(iid); id != nullptr) {
    return *id;
  }
  auto* view = sequence_state_->GetInternedMessageView(
      InternedData::kV8ScriptFieldNumber, iid);
  if (!view) {
    outer_.context_->storage->IncrementStats(stats::v8_intern_errors);
    return std::nullopt;
  }

  tables::V8ScriptTable::Id v8_script_id =
      outer_.InternV8Script(ToConstBytes(view->message()), v8_isolate_id);
  scripts_.Insert(iid, v8_script_id);
  return v8_script_id;
}

}  // namespace trace_processor
}  // namespace perfetto
