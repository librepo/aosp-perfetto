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

#include "src/trace_processor/importers/proto/v8_tracker.h"
#include <cstdint>
#include <optional>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <sstream>
#include <utility>

namespace perfetto {
namespace trace_processor {

V8Tracker::V8Tracker(TraceProcessorContext* context) : context_(*context) {}
void V8Tracker::OnCodeCreate(
    int64_t ts,
    tables::V8InstructionStreamTable::RowReference v8_instrunction_stream) {
  CheckEventTs(ts);
  AddressRange range{
      static_cast<uint64_t>(v8_instrunction_stream.instruction_start()),
      static_cast<uint64_t>(v8_instrunction_stream.instruction_start()) +
          static_cast<uint64_t>(v8_instrunction_stream.instruction_size())};
  if (!range.IsValid()) {
    return;
  }

  UniquePid upid = GetV8IsolateFor(v8_instrunction_stream).upid();

  GetMap(upid).InsertInstructionStream(ts, range, v8_instrunction_stream.id());
}

V8Tracker::InstructionStreamMap& V8Tracker::GetMap(UniquePid upid) {
  auto it = processes_.find(upid);
  if (it == processes_.end()) {
    it = processes_.emplace(upid, InstructionStreamMap(&context_)).first;
  }
  return it->second;
}

void V8Tracker::InstructionStreamMap::InsertInstructionStream(
    int64_t ts,
    AddressRange range,
    tables::V8InstructionStreamTable::Id v8_instrunction_stream_id) {
  auto it = DeleteInstructionStreamAndCodeInRange(ts, range);
  streams_.emplace_hint(it, range, v8_instrunction_stream_id);
}

V8Tracker::InstructionStreamMap::iterator
V8Tracker::InstructionStreamMap::DeleteInstructionStreamAndCodeInRange(
    int64_t ts,
    AddressRange range) {
  auto it = streams_.upper_bound(range.start);
  PERFETTO_DCHECK(it == streams_.end() || range.start < it->first.end);

  while (it != streams_.end() && range.end > it->first.start) {
    auto v8_instruction_stream =
        context_.storage->mutable_v8_instruction_stream_table()
            ->FindById(it->second)
            .value();
    auto v8_code = context_.storage->mutable_v8_code_table()
                       ->FindById(v8_instruction_stream.v8_code_id())
                       .value();
    v8_instruction_stream.set_delete_ts(ts);
    v8_code.set_delete_ts(ts);
    it = streams_.erase(it);
  }
  return it;
}

std::optional<tables::V8InstructionStreamTable::ConstRowReference>
V8Tracker::InstructionStreamMap::DeleteInstructionStream(
    int64_t ts,
    AddressRange instruction_stream) {
  auto it = streams_.upper_bound(instruction_stream.start);
  if (it == streams_.end() || it->first != instruction_stream) {
    return std::nullopt;
  }

  auto v8_instruction_stream =
      context_.storage->mutable_v8_instruction_stream_table()
          ->FindById(it->second)
          .value();

  v8_instruction_stream.set_delete_ts(ts);
  streams_.erase(it);

  return v8_instruction_stream;
}

void V8Tracker::OnCodeMove(
    int64_t ts,
    tables::V8IsolateTable::ConstRowReference v8_isolate,
    const protos::pbzero::V8CodeMove::Decoder& v8_code_move) {
  CheckEventTs(ts);
  AddressRange from{
      static_cast<uint64_t>(v8_code_move.from_instruction_start_address()),
      static_cast<uint64_t>(v8_code_move.from_instruction_start_address()) +
          static_cast<uint64_t>(v8_code_move.instruction_size_bytes())};
  AddressRange to{
      static_cast<uint64_t>(v8_code_move.to_instruction_start_address()),
      static_cast<uint64_t>(v8_code_move.to_instruction_start_address()) +
          static_cast<uint64_t>(v8_code_move.instruction_size_bytes())};
  if (!from.IsValid() || !to.IsValid()) {
    return;
  }

  auto& map = GetMap(v8_isolate.upid());

  auto from_v8_instructions_stream = map.DeleteInstructionStream(ts, from);
  if (!from_v8_instructions_stream) {
    map.DeleteInstructionStreamAndCodeInRange(ts, to);
    return;
  }

  tables::V8InstructionStreamTable::Row row;
  row.v8_code_id = from_v8_instructions_stream->v8_code_id();
  row.create_ts = ts;
  row.delete_ts = std::nullopt;
  row.instruction_start =
      static_cast<int64_t>(v8_code_move.to_instruction_start_address());
  row.instruction_size =
      static_cast<int64_t>(v8_code_move.instruction_size_bytes());
  row.instructions = std::nullopt;
  auto to_v8_instructions_stream_id =
      context_.storage->mutable_v8_instruction_stream_table()->Insert(row).id;
  map.InsertInstructionStream(ts, to, to_v8_instructions_stream_id);
}

std::optional<tables::V8StackFrameTable::Id> V8Tracker::MaybeAddV8Frame(
    int64_t ts,
    UniquePid upid,
    MappingId stack_frame_mapping_id,
    uint64_t rel_pc) {
  CheckEventTs(ts);

  auto it = processes_.find(upid);
  if (it == processes_.end()) {
    return std::nullopt;
  }
  const InstructionStreamMap& map = it->second;

  auto pc = GetAbsolutePc(stack_frame_mapping_id, rel_pc);

  auto v8_instructions_stream_id = map.FindPc(pc);
  if (!v8_instructions_stream_id) {
    return std::nullopt;
  }

  tables::V8StackFrameTable::Row row;
  row.name = GetFunctionNameForFrame(*v8_instructions_stream_id, pc);
  row.mapping = stack_frame_mapping_id;
  row.rel_pc = static_cast<int64_t>(rel_pc);
  row.symbol_set_id = std::nullopt;
  row.deobfuscated_name = std::nullopt;
  row.v8_instruction_stream_id = *v8_instructions_stream_id;

  if (auto idx = stack_index_.find(row); idx != stack_index_.end()) {
    return idx->second;
  }

  auto id = context_.storage->mutable_v8_stack_frame_table()
                ->Insert(std::move(row))
                .id;
  stack_index_.emplace(row, id);

  return id;
}

tables::V8IsolateTable::RowReference V8Tracker::GetV8IsolateFor(
    tables::V8InstructionStreamTable::ConstRowReference
        v8_instrunction_stream) {
  auto v8_code = context_.storage->mutable_v8_code_table()
                     ->FindById(v8_instrunction_stream.v8_code_id())
                     .value();
  return context_.storage->mutable_v8_isolate_table()
      ->FindById(v8_code.v8_isolate_id())
      .value();
}

void V8Tracker::CheckEventTs(int64_t ts) {
  PERFETTO_CHECK(ts >= last_seen_ts_);
  last_seen_ts_ = ts;
}

StringId V8Tracker::GetFunctionNameForFrame(
    tables::V8InstructionStreamTable::Id v8_instruction_stream_id,
    uint64_t pc) {
  auto v8_code = context_.storage->v8_code_table()
                     .FindById(context_.storage->v8_instruction_stream_table()
                                   .FindById(v8_instruction_stream_id)
                                   .value()
                                   .v8_code_id())
                     .value();

  if (v8_code.v8_function_id().has_value()) {
    auto function = context_.storage->v8_function_table()
                        .FindById(*v8_code.v8_function_id())
                        .value();
    return function.name();
  }

  std::stringstream s;
  s << "[" << context_.storage->GetString(v8_code.kind()).c_str() << " "
    << base::Uint64ToHexString(pc) << "]";
  return context_.storage->InternString(base::StringView(s.str()));
}

uint64_t V8Tracker::GetAbsolutePc(MappingId mapping_id, uint64_t rel_pc) const {
  auto mapping = context_.storage->stack_profile_mapping_table()
                     .FindById(mapping_id)
                     .value();

  return rel_pc + static_cast<uint64_t>(mapping.start());
}

std::optional<tables::V8InstructionStreamTable::Id>
V8Tracker::InstructionStreamMap::FindPc(uint64_t pc) const {
  auto it = streams_.upper_bound(pc);

  if (it != streams_.end() && it->first.Contains(pc)) {
    return it->second;
  }
  return std::nullopt;
}

}  // namespace trace_processor
}  // namespace perfetto
