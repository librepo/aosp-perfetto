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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_

#include <cstddef>
#include <cstdint>

#include <map>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_processor_storage.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/v8_tables_py.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class V8Tracker {
 public:
  explicit V8Tracker(TraceProcessorContext* context);

  void OnCodeLoad(int64_t ts,
                  tables::V8IsolateTable::Id v8_isolate_id,
                  tables::V8CodeTable::ConstRowReference v8_code);

  std::optional<tables::V8StackFrameTable::Id> MaybeAddV8Frame(
      UniquePid upid,
      std::optional<MappingId> stack_frame_mapping_id,
      uint64_t rel_pc);

 private:
  template <class T>
  struct TableIdHash {
    std::size_t operator()(typename T::Id id) const {
      return std::hash<uint32_t>{}(id.value);
    }
  };
  struct AddressRange {
    uint64_t start;
    uint64_t end;
    bool Contains(uint64_t addr) const { return start <= addr && addr < end; }

    bool Contains(AddressRange other) const {
      return start <= other.start && other.end <= end;
    }

    bool Overlaps(AddressRange other) const {
      return start < other.end && other.start < end;
    }

    bool operator<(const AddressRange& other) const {
      return start < other.start;
    }

    bool operator==(const AddressRange& other) const {
      return start == other.start && end == other.end;
    }

    bool operator!=(const AddressRange& other) const {
      return !(*this == other);
    }

    bool IsValid() const { return start < end; }
  };

  class CodeMap {
   public:
    void RemoveCodeInRange(tables::V8CodeTable& code_table,
                           int64_t ts,
                           AddressRange range);
    bool Insert(AddressRange range, tables::V8CodeTable::Id v8_code_id);
    std::optional<tables::V8CodeTable::Id> FindPc(uint64_t pc) const;

   private:
    std::map<AddressRange, tables::V8CodeTable::Id> ranges_;
  };

  struct CodeMappingEntry {
    tables::StackProfileMappingTable::Id mapping_id;
    tables::V8CodeTable::Id v8_code_id;
  };

  class CodeMapping {
   public:
    explicit CodeMapping(
        tables::StackProfileMappingTable::ConstRowReference mapping);

    bool Insert(AddressRange range, tables::V8CodeTable::Id v8_code_id);
    bool InsertWithOverwrite(tables::V8CodeTable& code_table,
                             int64_t ts,
                             AddressRange range,
                             tables::V8CodeTable::Id v8_code_id);

    std::optional<CodeMappingEntry> FindPc(uint64_t pc) const;

   private:
    AddressRange range_;
    tables::StackProfileMappingTable::Id mapping_id_;
    CodeMap code_map_;
  };

  class Process;

  class Isolate {
   public:
    Isolate(Process* process,
            tables::StackProfileMappingTable::ConstRowReference heap_mapping);
    void OnCodeLoad(tables::V8CodeTable& code_table,
                    int64_t ts,
                    AddressRange range,
                    tables::V8CodeTable::Id v8_code_id);
    std::optional<CodeMappingEntry> FindPc(uint64_t pc) const;

   private:
    Process& process_;
    CodeMapping heap_;
  };
  using IsolateMap = std::unordered_map<tables::V8IsolateTable::Id,
                                        Isolate*,
                                        TableIdHash<tables::V8IsolateTable>>;
  class Process {
   public:
    std::optional<CodeMappingEntry> FindPc(uint64_t pc) const;
    Isolate* CreateIsolate(
        TraceStorage& storage,
        tables::V8IsolateTable::ConstRowReference v8_isolate);
    void OnCodeLoad(AddressRange range, tables::V8CodeTable::Id v8_code_id);

   private:
    std::optional<CodeMapping> builtin_functions_;
    std::unordered_map<tables::V8IsolateTable::Id,
                       Isolate,
                       TableIdHash<tables::V8IsolateTable>>
        isolates_;
  };

  using Processes = std::map<UniquePid, Process>;

  tables::SymbolTable::Id InsertSymbol(
      tables::V8CodeTable::ConstRowReference code);

  StringId GetEmptyStringId();

  Isolate& GetOrCreateIsolate(tables::V8IsolateTable::Id v8_isolate_id);
  uint64_t GetPc(std::optional<MappingId> mapping_id, uint64_t rel_pc) const;
  std::optional<StringId> GetFunctionName(
      std::optional<tables::V8FunctionTable::Id> v8_function_id);

  TraceProcessorContext& context_;
  StringId empty_{StringId::Null()};
  Processes processes_;
  IsolateMap isolates_;

  std::map<tables::SymbolTable::Row, tables::SymbolTable::Id> seen_symbols_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_V8_TRACKER_H_
