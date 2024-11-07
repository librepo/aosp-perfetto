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

#include "src/trace_processor/importers/common/symbol_tracker.h"
#include <cstdint>
#include <optional>
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/build_id.h"

namespace perfetto {
namespace trace_processor {

std::optional<SymbolSetId> SymbolTracker::Symbolize(MappingId mapping_id,
                                                    uint64_t rel_pc) {
  auto mapping =
      *context_->storage->stack_profile_mapping_table().FindById(mapping_id);
  if (auto it = module_symbols_by_build_id_.Find(mapping.build_id()); it) {
    auto sym = (*it)->symbols.find(rel_pc);
    if (sym != (*it)->symbols.end()) {
      return sym->second;
    }
  }
  if (auto it = module_symbols_by_path_.Find(mapping.name()); it) {
    auto sym = (*it)->symbols.find(rel_pc);
    if (sym != (*it)->symbols.end()) {
      return sym->second;
    }
  }
  return std::nullopt;
}

tables::SymbolTable::ConstRowReference
SymbolTracker::LeastInlinedSymbolForSetId(SymbolSetId set_id) {
  const auto& table = context_->storage->symbol_table();
  Query q;
  q.constraints = {table.symbol_set_id().eq(set_id)};
  q.orders = {Order{table.id().index_in_table(), true}};
  auto it = table.FilterToIterator(q);
  PERFETTO_CHECK(it);
  return it.row_reference();
}

uint32_t SymbolTracker::InternSymbol(StringId name,
                                     StringId source_file,
                                     uint32_t line_number) {
  uint32_t symbol_set_id = context_->storage->symbol_table().row_count();
  auto id = context_->storage->mutable_symbol_table()
                ->Insert({symbol_set_id, name, source_file, line_number})
                .id;
  PERFETTO_CHECK(id.value == symbol_set_id);
  return symbol_set_id;
}

void SymbolTracker::AddModuleSymbols(
    const protos::pbzero::ModuleSymbols::Decoder& decoder) {
  ModuleSymbols module_symbols = InternModuleSymbols(decoder);

  if (module_symbols.build_id == kNullStringId &&
      module_symbols.path == kNullStringId) {
    return;
  }

  module_symbols_.push_back(std::move(module_symbols));

  ModuleSymbols* ptr = &module_symbols_.back();
  if (ptr->build_id != kNullStringId) {
    module_symbols_by_build_id_.Insert(ptr->build_id, ptr);
  }

  if (ptr->path != kNullStringId) {
    module_symbols_by_path_.Insert(ptr->path, ptr);
  }
}

SymbolTracker::ModuleSymbols SymbolTracker::InternModuleSymbols(
    const protos::pbzero::ModuleSymbols::Decoder& decoder) {
  ModuleSymbols module_symbols;
  auto path = decoder.path();
  BuildId build_id = BuildId::FromRaw(decoder.build_id());

  module_symbols.build_id =
      build_id.size() != 0 ? InternString(build_id.ToHex()) : kNullStringId;
  module_symbols.path =
      path.size != 0 ? context_->storage->InternString(path) : kNullStringId;

  for (auto addr_it = decoder.address_symbols(); addr_it; ++addr_it) {
    protos::pbzero::AddressSymbols::Decoder address_symbols(*addr_it);
    std::optional<SymbolSetId> symbol_set_id =
        InternLines(address_symbols.lines());
    if (!symbol_set_id || !address_symbols.has_address()) {
      continue;
    }
    module_symbols.symbols.emplace(address_symbols.address(), *symbol_set_id);
  }

  return module_symbols;
}

std::optional<SymbolSetId> SymbolTracker::InternLines(
    ::protozero::RepeatedFieldIterator<::protozero::ConstBytes> line_it) {
  uint32_t symbol_set_id = context_->storage->symbol_table().row_count();

  bool has_lines = false;

  for (; line_it; ++line_it) {
    protos::pbzero::Line::Decoder line(*line_it);
    auto file_name = line.source_file_name();
    context_->storage->mutable_symbol_table()->Insert(
        {symbol_set_id, context_->storage->InternString(line.function_name()),
         file_name.size == 0 ? kNullStringId
                             : context_->storage->InternString(file_name),
         line.has_line_number() && file_name.size != 0
             ? std::make_optional(line.line_number())
             : std::nullopt});
    has_lines = true;
  }
  if (!has_lines) {
    return std::nullopt;
  }
  return symbol_set_id;
}

StringId SymbolTracker::InternString(std::string_view str) {
  return context_->storage->InternString(
      base::StringView(str.data(), str.size()));
}

}  // namespace trace_processor
}  // namespace perfetto
