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
void V8Tracker::OnCodeLoad(int64_t ts,
                           tables::V8CodeTable::RowReference v8_code) {
  CheckEventTs(ts);
  AddressRange range{static_cast<uint64_t>(v8_code.start()),
                     static_cast<uint64_t>(v8_code.start()) +
                         static_cast<uint64_t>(v8_code.size())};
  if (!range.IsValid()) {
    return;
  }

  auto v8_isolate = context_.storage->v8_isolate_table()
                        .FindById(v8_code.v8_isolate_id())
                        .value();
  processes_[v8_isolate.upid()].RemoveOverlapsAndInsert(ts, range, v8_code);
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
  const CodeMap& code_map = it->second;

  auto pc = GetAbsolutePc(stack_frame_mapping_id, rel_pc);

  auto v8_code = code_map.FindPc(pc);
  if (!v8_code) {
    return std::nullopt;
  }

  tables::V8StackFrameTable::Row row;
  row.name = GetFunctionNameForFrame(*v8_code);
  row.mapping = stack_frame_mapping_id;
  row.rel_pc = static_cast<int64_t>(rel_pc);
  row.symbol_set_id = std::nullopt;
  row.deobfuscated_name = std::nullopt;
  row.v8_code_id = v8_code->id();

  if (auto idx = stack_index_.find(row); idx != stack_index_.end()) {
    return idx->second;
  }

  auto id = context_.storage->mutable_v8_stack_frame_table()
                ->Insert(std::move(row))
                .id;
  stack_index_.emplace(row, id);

  return id;
}

void V8Tracker::CheckEventTs(int64_t ts) {
  PERFETTO_CHECK(ts >= last_seen_ts_);
  last_seen_ts_ = ts;
}

StringId V8Tracker::GetFunctionNameForFrame(
    tables::V8CodeTable::ConstRowReference v8_code) {
  if (v8_code.v8_function_id().has_value()) {
    auto function = context_.storage->v8_function_table()
                        .FindById(*v8_code.v8_function_id())
                        .value();
    return function.name();
  }

  std::stringstream s;
  s << "[" << context_.storage->GetString(v8_code.kind()).c_str() << " "
    << base::Uint64ToHexString(static_cast<uint64_t>(v8_code.start())) << "]";
  return context_.storage->InternString(base::StringView(s.str()));
}

uint64_t V8Tracker::GetAbsolutePc(MappingId mapping_id, uint64_t rel_pc) const {
  auto mapping = context_.storage->stack_profile_mapping_table()
                     .FindById(mapping_id)
                     .value();

  return rel_pc + static_cast<uint64_t>(mapping.start());
}

void V8Tracker::CodeMap::RemoveOverlapsAndInsert(
    int64_t ts,
    AddressRange range,
    tables::V8CodeTable::RowReference v8_code) {
  auto it = ranges_.upper_bound(range.start);
  PERFETTO_DCHECK(it == ranges_.end() || range.start < it->first.end);

  while (it != ranges_.end() && range.end > it->first.start) {
    it->second.set_delete_ts(ts);
    it = ranges_.erase(it);
  }
  ranges_.emplace_hint(it, range, v8_code);
}

std::optional<tables::V8CodeTable::RowReference> V8Tracker::CodeMap::FindPc(
    uint64_t pc) const {
  auto it = ranges_.upper_bound(pc);

  if (it != ranges_.end() && it->first.Contains(pc)) {
    return it->second;
  }
  return std::nullopt;
}

}  // namespace trace_processor
}  // namespace perfetto
