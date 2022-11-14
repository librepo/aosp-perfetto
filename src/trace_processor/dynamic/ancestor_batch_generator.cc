/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/trace_processor/dynamic/ancestor_batch_generator.h"

#include <memory>
#include <set>

#include "src/trace_processor/dynamic/ancestor_generator.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace tables {

#define PERFETTO_TP_SLICE_WITH_ANCESTOR_TABLE_DEF(NAME, PARENT, C) \
  NAME(SliceWithAncestor, "slice_with_ancestor")                   \
  PARENT(PERFETTO_TP_SLICE_TABLE_DEF, C)                           \
  C(StringPool::Id, parent_cat)

PERFETTO_TP_TABLE(PERFETTO_TP_SLICE_WITH_ANCESTOR_TABLE_DEF);

}  // namespace tables

AncestorBatchGenerator::AncestorBatchGenerator(TraceProcessorContext* context)
    : context_(context) {}

base::Status AncestorBatchGenerator::ValidateConstraints(
    const QueryConstraints&) {
  return base::OkStatus();
}

base::Status AncestorBatchGenerator::ComputeTable(
    const std::vector<Constraint>&,
    const std::vector<Order>&,
    const BitVector&,
    std::unique_ptr<Table>& table_return) {
  const auto& slice = context_->storage->slice_table();
  std::vector<uint32_t> left;
  left.reserve(slice.row_count());
  std::vector<uint32_t> right;
  right.reserve(slice.row_count());
  for (auto it = slice.IterateRows(); it; ++it) {
    auto rows = *AncestorGenerator::GetAncestorSlices(
        context_->storage->slice_table(), it.id());
    for (auto row : rows) {
      left.emplace_back(it.row_number().row_number());
      right.emplace_back(row.row_number());
    }
  }

  std::vector<const char*> vec = {nullptr, nullptr,           nullptr, nullptr,
                                  nullptr, "parent_category", nullptr, nullptr,
                                  nullptr, nullptr,           nullptr, nullptr};
  table_return.reset(
      new Table(slice.Join(std::move(left), slice, std::move(right), vec)));

  return base::OkStatus();
}

Table::Schema AncestorBatchGenerator::CreateSchema() {
  return tables::SliceWithAncestor::Schema();
}

std::string AncestorBatchGenerator::TableName() {
  return tables::SliceWithAncestor::Name();
}

uint32_t AncestorBatchGenerator::EstimateRowCount() {
  return context_->storage->slice_table().row_count();
}

}  // namespace trace_processor
}  // namespace perfetto
