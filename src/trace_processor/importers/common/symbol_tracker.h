/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_SYMBOL_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_SYMBOL_TRACKER_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string_view>

#include "perfetto/ext/base/flat_hash_map.h"
#include "src/trace_processor/storage/trace_storage.h"

#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "src/trace_processor/tables/profiler_tables_py.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

using SymbolSetId = uint32_t;

class SymbolTracker {
 public:
  explicit SymbolTracker(TraceProcessorContext* context) : context_(context) {}

  void AddModuleSymbols(const protos::pbzero::ModuleSymbols::Decoder& decoder);

  std::optional<SymbolSetId> Symbolize(MappingId mapping, uint64_t rel_pc);
  tables::SymbolTable::ConstRowReference LeastInlinedSymbolForSetId(
      SymbolSetId set_id);

  uint32_t InternSymbol(StringId name,
                        StringId source_file,
                        uint32_t line_number);

 private:
  class NameAndBuildId {
   public:
    NameAndBuildId(TraceStorage& storage,
                   const protos::pbzero::ModuleSymbols::Decoder& decoder);
    explicit NameAndBuildId(
        tables::StackProfileMappingTable::ConstRowReference mapping)
        : name_(mapping.name()), build_id_(mapping.build_id()) {}

    bool operator==(const NameAndBuildId& o) const {
      return name_ == o.name_ && build_id_ == o.build_id_;
    }

    bool operator!=(const NameAndBuildId& o) const { return !(*this == o); }

    struct Hasher {
      size_t operator()(const NameAndBuildId& o) const {
        base::Hasher hasher;
        hasher.Update(o.name_.raw_id());
        hasher.Update(o.build_id_.raw_id());
        return static_cast<size_t>(hasher.digest());
      }
    };

   private:
    StringId name_;
    StringId build_id_;
  };

  using ModuleSymbols = std::map<uint64_t, SymbolSetId>;

  std::optional<SymbolSetId> InternLines(
      ::protozero::RepeatedFieldIterator<::protozero::ConstBytes> lines);

  StringId InternString(std::string_view str);

  TraceProcessorContext* const context_;
  base::FlatHashMap<NameAndBuildId, ModuleSymbols, NameAndBuildId::Hasher>
      module_symbols_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_SYMBOL_TRACKER_H_
