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
#include <iterator>
#include <optional>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <iostream>
#include <sstream>
#include <utility>

namespace perfetto {
namespace trace_processor {

V8Tracker::V8Tracker(TraceProcessorContext* context) : context_(*context) {}
void V8Tracker::OnCodeLoad(int64_t ts,
                           tables::V8IsolateTable::Id v8_isolate_id,
                           tables::V8CodeTable::ConstRowReference v8_code) {
  AddressRange range{static_cast<uint64_t>(v8_code.start()),
                     static_cast<uint64_t>(v8_code.start()) +
                         static_cast<uint64_t>(v8_code.size())};
  if (!range.IsValid()) {
    return;
  }

  GetOrCreateIsolate(v8_isolate_id)
      .OnCodeLoad(*context_.storage->mutable_v8_code_table(), ts, range,
                  v8_code.id());
}

std::optional<tables::V8StackFrameTable::Id> V8Tracker::MaybeAddV8Frame(
    UniquePid upid,
    std::optional<MappingId> stack_frame_mapping_id,
    uint64_t rel_pc) {
  auto it = processes_.find(upid);
  if (it == processes_.end()) {
    return std::nullopt;
  }
  Process& process = it->second;

  auto pc = GetPc(stack_frame_mapping_id, rel_pc);

  auto entry = process.FindPc(pc);
  if (!entry) {
    return std::nullopt;
  }

  auto code =
      context_.storage->v8_code_table().FindById(entry->v8_code_id).value();
  auto mapping = context_.storage->stack_profile_mapping_table()
                     .FindById(entry->mapping_id)
                     .value();

  auto function_name = GetFunctionName(code.v8_function_id());

  tables::V8StackFrameTable::Row row;
  row.name = function_name ? *function_name : GetEmptyStringId();
  row.mapping = mapping.id();
  row.rel_pc =
      static_cast<int64_t>(pc - static_cast<uint64_t>(mapping.start()));
  row.symbol_set_id = InsertSymbol(code).value;
  row.deobfuscated_name = function_name;
  row.v8_code_id = code.id();

  // TODO(carlscab): Dedup
  return context_.storage->mutable_v8_stack_frame_table()
      ->Insert(std::move(row))
      .id;
}

V8Tracker::Isolate& V8Tracker::GetOrCreateIsolate(
    tables::V8IsolateTable::Id v8_isolate_id) {
  auto it = isolates_.find(v8_isolate_id);
  if (it != isolates_.end()) {
    return *it->second;
  }

  auto v8_isolate =
      context_.storage->v8_isolate_table().FindById(v8_isolate_id).value();

  Isolate* isolate_ptr = processes_[v8_isolate.upid()].CreateIsolate(
      *context_.storage, v8_isolate);

  isolates_.emplace(v8_isolate_id, isolate_ptr);

  return *isolate_ptr;
}

V8Tracker::Isolate* V8Tracker::Process::CreateIsolate(
    TraceStorage& storage,
    tables::V8IsolateTable::ConstRowReference v8_isolate) {
  auto heap_mapping = storage.stack_profile_mapping_table()
                          .FindById(v8_isolate.code_mapping_id())
                          .value();

  return &isolates_.emplace(v8_isolate.id(), Isolate(this, heap_mapping))
              .first->second;
}

std::optional<StringId> V8Tracker::GetFunctionName(
    std::optional<tables::V8FunctionTable::Id> v8_function_id) {
  if (!v8_function_id) {
    return std::nullopt;
  }

  return context_.storage->v8_function_table()
      .FindById(*v8_function_id)
      .value()
      .name();
}

uint64_t V8Tracker::GetPc(std::optional<MappingId> mapping_id,
                          uint64_t rel_pc) const {
  if (!mapping_id) {
    return rel_pc;
  }
  auto mapping = context_.storage->stack_profile_mapping_table()
                     .FindById(*mapping_id)
                     .value();

  return rel_pc + static_cast<uint64_t>(mapping.start());
}

tables::SymbolTable::Id V8Tracker::InsertSymbol(
    tables::V8CodeTable::ConstRowReference code) {
  StringId name = GetEmptyStringId();
  StringId source_file = GetEmptyStringId();
  uint32_t line_number = 0;

  if (code.v8_function_id().has_value()) {
    auto function = context_.storage->v8_function_table()
                        .FindById(*code.v8_function_id())
                        .value();
    name = function.name();

    if (function.v8_script_id().has_value()) {
      source_file = context_.storage->v8_script_table()
                        .FindById(*function.v8_script_id())
                        ->name();
    }
  }

  if (name == GetEmptyStringId()) {
    std::stringstream s;
    s << "[" << context_.storage->GetString(code.kind()).c_str() << " "
      << base::Uint64ToHexString(static_cast<uint64_t>(code.start())) << "]";
    name = context_.storage->InternString(base::StringView(s.str()));
  }

  // TODO(carlscab): Deduplicate entries, expecially given the else branch
  // above.
  uint32_t symbol_set_id = context_.storage->symbol_table().row_count();
  return context_.storage->mutable_symbol_table()
      ->Insert({symbol_set_id, name, source_file, line_number})
      .id;
}

StringId V8Tracker::GetEmptyStringId() {
  if (empty_.is_null()) {
    empty_ = context_.storage->InternString("");
  }
  return empty_;
}

std::optional<V8Tracker::CodeMappingEntry> V8Tracker::Isolate::FindPc(
    uint64_t pc) const {
  return heap_.FindPc(pc);
}

std::optional<V8Tracker::CodeMappingEntry> V8Tracker::Process::FindPc(
    uint64_t pc) const {
  if (builtin_functions_) {
    auto res = builtin_functions_->FindPc(pc);
    if (res) {
      return res;
    }
  }
  for (const auto& [id, isolate] : isolates_) {
    auto res = isolate.FindPc(pc);
    if (res) {
      return res;
    }
  }
  return std::nullopt;
}

V8Tracker::Isolate::Isolate(
    Process* process,
    tables::StackProfileMappingTable::ConstRowReference heap_mapping)
    : process_(*process), heap_(heap_mapping) {}

void V8Tracker::Isolate::OnCodeLoad(tables::V8CodeTable& code_table,
                                    int64_t ts,
                                    AddressRange range,
                                    tables::V8CodeTable::Id v8_code_id) {
  if (!heap_.InsertWithOverwrite(code_table, ts, range, v8_code_id)) {
    process_.OnCodeLoad(range, v8_code_id);
  }
}

void V8Tracker::Process::OnCodeLoad(AddressRange range,
                                    tables::V8CodeTable::Id v8_code_id) {
  if (!builtin_functions_) {
    // TODO(carlscab): Log error
    return;
  }

  if (!builtin_functions_->Insert(range, v8_code_id)) {
    // TODO(carlscab): Log error
    return;
  }
}

void V8Tracker::CodeMap::RemoveCodeInRange(tables::V8CodeTable& code_table,
                                           int64_t ts,
                                           AddressRange range) {
  auto it = ranges_.upper_bound(range);
  if (it != ranges_.begin()) {
    auto prev = std::prev(it);
    if (prev->first.Contains(range.start)) {
      it = prev;
    }
  }

  while (it != ranges_.end() && it->first.start < range.end) {
    code_table.FindById(it->second)->set_delete_ts(ts);
    it = ranges_.erase(it);
  }
}

bool V8Tracker::CodeMap::Insert(AddressRange range,
                                tables::V8CodeTable::Id v8_code_id) {
  auto it = ranges_.upper_bound(range);

  if (it != ranges_.begin() && std::prev(it)->first.Overlaps(range)) {
    return false;
  }
  if (it != ranges_.end() && it->first.Overlaps(range)) {
    return false;
  }

  ranges_.emplace_hint(it, range, v8_code_id);
  return true;
}

std::optional<tables::V8CodeTable::Id> V8Tracker::CodeMap::FindPc(
    uint64_t pc) const {
  auto it = ranges_.upper_bound({pc, pc});
  if (it == ranges_.begin()) {
    return std::nullopt;
  }
  --it;
  if (!it->first.Contains(pc)) {
    return std::nullopt;
  }
  return it->second;
}

V8Tracker::CodeMapping::CodeMapping(
    tables::StackProfileMappingTable::ConstRowReference mapping)
    : range_{static_cast<uint64_t>(mapping.start()),
             static_cast<uint64_t>(mapping.end())},
      mapping_id_(mapping.id()) {}

std::optional<V8Tracker::CodeMappingEntry> V8Tracker::CodeMapping::FindPc(
    uint64_t pc) const {
  auto v8_code_id = code_map_.FindPc(pc);
  if (!v8_code_id) {
    return std::nullopt;
  }

  return CodeMappingEntry{mapping_id_, *v8_code_id};
}

bool V8Tracker::CodeMapping::Insert(AddressRange range,
                                    tables::V8CodeTable::Id v8_code_id) {
  if (!range_.Contains(range)) {
    return false;
  }

  return code_map_.Insert(range, v8_code_id);
}

bool V8Tracker::CodeMapping::InsertWithOverwrite(
    tables::V8CodeTable& code_table,
    int64_t ts,
    AddressRange range,
    tables::V8CodeTable::Id v8_code_id) {
  if (!range_.Contains(range)) {
    return false;
  }

  code_map_.RemoveCodeInRange(code_table, ts, range);
  PERFETTO_CHECK(code_map_.Insert(range, v8_code_id));
  return true;
}

}  // namespace trace_processor
}  // namespace perfetto
