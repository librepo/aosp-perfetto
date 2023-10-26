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
#include "perfetto/ext/base/string_view.h"
#include "protos/perfetto/trace/chrome/v8.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/importers/proto/v8_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <iostream>
#include <optional>

namespace perfetto {
namespace trace_processor {
namespace {

using ::perfetto::protos::pbzero::InternedData;
using ::perfetto::protos::pbzero::TracePacket;

using V8CodeProto = ::perfetto::protos::pbzero::V8Code;
using V8CodeLoadProto = ::perfetto::protos::pbzero::V8CodeLoad;
using V8EventProto = ::perfetto::protos::pbzero::V8Event;
using V8FunctionProto = ::perfetto::protos::pbzero::V8Function;
using V8FunctionNameProto = ::perfetto::protos::pbzero::V8FunctionName;
using V8IsolateProto = ::perfetto::protos::pbzero::V8Isolate;
using V8ScriptProto = ::perfetto::protos::pbzero::V8Script;
using V8CodeRangeProto = ::perfetto::protos::pbzero::V8CodeRange;

const char* KindToString(V8CodeProto::Kind kind) {
  switch (kind) {
    case V8CodeProto::KIND_UNKNOWN:
      return "UNKNOWN";
    case V8CodeProto::KIND_BYTECODE_HANDLER:
      return "BYTECODE_HANDLER";
    case V8CodeProto::KIND_FOR_TESTING:
      return "FOR_TESTING";
    case V8CodeProto::KIND_BUILTIN:
      return "BUILTIN";
    case V8CodeProto::KIND_REGEXP:
      return "REGEXP";
    case V8CodeProto::KIND_WASM_FUNCTION:
      return "WASM_FUNCTION";
    case V8CodeProto::KIND_WASM_TO_CAPI_FUNCTION:
      return "WASM_TO_CAPI_FUNCTION";
    case V8CodeProto::KIND_WASM_TO_JS_FUNCTION:
      return "WASM_TO_JS_FUNCTION";
    case V8CodeProto::KIND_JS_TO_WASM_FUNCTION:
      return "JS_TO_WASM_FUNCTION";
    case V8CodeProto::KIND_JS_TO_JS_FUNCTION:
      return "JS_TO_JS_FUNCTION";
    case V8CodeProto::KIND_C_WASM_ENTRY:
      return "C_WASM_ENTRY";
    case V8CodeProto::KIND_INTERPRETED_FUNCTION:
      return "INTERPRETED_FUNCTION";
    case V8CodeProto::KIND_BASELINE:
      return "BASELINE";
    case V8CodeProto::KIND_MAGLEV:
      return "MAGLEV";
    case V8CodeProto::KIND_TURBOFAN:
      return "TURBOFAN";
  }
  return "UNKNOWN";
}

}  // namespace

V8Module::V8Module(TraceProcessorContext* context) : context_(context) {
  RegisterForField(TracePacket::kV8EventFieldNumber, context);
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
  if (field_id != TracePacket::kV8EventFieldNumber) {
    return;
  }

  V8EventProto::Decoder event(decoder.v8_event().data, decoder.v8_event().size);
  ParseV8Event(event, ts, data);
}

void V8Module::ParseV8Event(const V8EventProto::Decoder& event,
                            int64_t ts,
                            const TracePacketData& data) {
  if (event.has_code_load()) {
    V8CodeLoadProto::Decoder code_load(event.code_load().data,
                                       event.code_load().size);
    ParseCodeLoad(code_load, ts, data);
  }
}

StringId V8Module::GetV8HeapModuleName() {
  return context_->storage->InternString("[v8 heap]");
}

void V8Module::ParseCodeLoad(
    const protos::pbzero::V8CodeLoad::Decoder& code_load,
    int64_t ts,
    const TracePacketData& data) {
  auto v8_isolate_id = LookupIsolate(data, code_load.isolate_iid());
  if (!v8_isolate_id) {
    // TODO(carlscab): Log error
    return;
  }

  V8FunctionProto::Decoder function(code_load.function().data,
                                    code_load.function().size);
  V8CodeProto::Decoder code(code_load.code().data, code_load.code().size);

  auto v8_function_id = InsertV8Function(function, data);
  auto v8_code_id = InsertV8Code(code, ts, v8_function_id);
  context_->v8_tracker->OnCodeLoad(ts, *v8_isolate_id, v8_code_id);
}

std::optional<tables::V8IsolateTable::Id> V8Module::LookupIsolate(
    const TracePacketData& data,
    uint64_t iid) {
  auto* isolate = data.sequence_state->LookupInternedMessage<
      InternedData::kV8IsolateFieldNumber, V8IsolateProto>(iid);
  if (!isolate) {
    return std::nullopt;
  }

  auto& isolate_ids = seq_state_map_[data.sequence_state->state()].isolate_ids_;

  if (auto it = isolate_ids.find(isolate->isolate_id());
      it != isolate_ids.end()) {
    isolate_ids.emplace(iid, it->second);
    return it->second;
  }

  tables::V8IsolateTable::Row row;
  row.upid = context_->process_tracker->GetOrCreateProcess(isolate->pid());
  row.code_mapping_id = InsertCodeRangeMapping(V8CodeRangeProto::Decoder(
      isolate->code_range().data, isolate->code_range().size));
  auto v8_isolate_id =
      context_->storage->mutable_v8_isolate_table()->Insert(row).id;

  isolate_ids.emplace(isolate->isolate_id(), v8_isolate_id);

  return v8_isolate_id;
}

std::optional<StringId> V8Module::LookupV8FunctionName(
    const TracePacketData& data,
    uint64_t iid) {
  auto* v8_function_name = data.sequence_state->LookupInternedMessage<
      InternedData::kV8FunctionNameFieldNumber, V8FunctionNameProto>(iid);
  if (!v8_function_name) {
    return std::nullopt;
  }

  auto bytes = v8_function_name->str();

  return context_->storage->InternString(
      base::StringView(reinterpret_cast<const char*>(bytes.data), bytes.size));
}

std::optional<tables::V8ScriptTable::Id> V8Module::LookupScript(
    const TracePacketData& data,
    uint64_t iid) {
  auto* script = data.sequence_state->LookupInternedMessage<
      InternedData::kV8ScriptFieldNumber, V8ScriptProto>(iid);
  if (!script) {
    return std::nullopt;
  }

  return InsertV8Script(*script);
}

void V8Module::NotifyEndOfFile() {}

tables::V8CodeTable::RowReference V8Module::InsertV8Code(
    const V8CodeProto::Decoder& code,
    int64_t ts,
    std::optional<tables::V8FunctionTable::Id> v8_function_id) {
  auto kind = context_->storage->InternString(
      KindToString(V8CodeProto::Kind(code.kind())));
  auto start = static_cast<int64_t>(code.start());
  auto size = static_cast<int64_t>(code.size());
  return context_->storage->mutable_v8_code_table()
      ->Insert({ts, std::nullopt, kind, start, size, StringId::Null(),
                v8_function_id})
      .row_reference;
}

tables::V8FunctionTable::Id V8Module::InsertV8Function(
    const protos::pbzero::V8Function::Decoder& function,
    const TracePacketData& data) {
  auto name = LookupV8FunctionName(data, function.name_iid());

  tables::V8FunctionTable::Row row;
  row.name = name ? *name : context_->storage->InternString("");
  row.v8_script_id = LookupScript(data, function.script_iid());
  row.line = function.line_num() == 0 ? std::nullopt
                                      : std::make_optional(function.line_num());
  row.column = function.column_num() == 0
                   ? std::nullopt
                   : std::make_optional(function.column_num());

  return context_->storage->mutable_v8_function_table()->Insert(row).id;
}

tables::V8ScriptTable::Id V8Module::InsertV8Script(
    const V8ScriptProto::Decoder& script) {
  auto name = context_->storage->InternString(script.name());

  auto it = scripts_.insert({{name}, tables::V8ScriptTable::Id()});
  if (it.second) {
    auto v8_function_id =
        context_->storage->mutable_v8_script_table()->Insert({name}).id;
    it.first->second = v8_function_id;
  }

  return it.first->second;
}

tables::StackProfileMappingTable::Id V8Module::InsertCodeRangeMapping(
    const V8CodeRangeProto::Decoder& code_range) {
  tables::StackProfileMappingTable::Row row;

  row.build_id = context_->storage->InternString("");
  row.start = static_cast<int64_t>(code_range.start());
  row.end = row.start + static_cast<int64_t>(code_range.size());
  row.name = context_->storage->InternString("[v8 code]");

  return context_->storage->mutable_stack_profile_mapping_table()
      ->Insert(row)
      .id;
}

}  // namespace trace_processor
}  // namespace perfetto
