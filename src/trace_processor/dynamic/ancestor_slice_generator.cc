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

#include "src/trace_processor/dynamic/ancestor_slice_generator.h"

#include <memory>
#include <set>

#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

AncestorSliceGenerator::AncestorSliceGenerator(TraceProcessorContext* context)
    : context_(context) {}

AncestorSliceGenerator::~AncestorSliceGenerator() = default;

util::Status AncestorSliceGenerator::ValidateConstraints(
    const QueryConstraints& qc) {
  using T = tables::AncestorSliceTable;

  const auto& cs = qc.constraints();

  auto slice_id_fn = [](const QueryConstraints::Constraint& c) {
    return c.column == static_cast<int>(T::ColumnIndex::child_id) &&
           c.op == SQLITE_INDEX_CONSTRAINT_EQ;
  };
  bool has_slice_id_cs =
      std::find_if(cs.begin(), cs.end(), slice_id_fn) != cs.end();

  return has_slice_id_cs
             ? util::OkStatus()
             : util::ErrStatus("Failed to find required constraints");
}

std::unique_ptr<Table> AncestorSliceGenerator::ComputeTable(
    const std::vector<Constraint>& cs,
    const std::vector<Order>&) {
  using T = tables::AncestorSliceTable;
  using S = tables::SliceTable;
  auto it = std::find_if(cs.begin(), cs.end(), [](const Constraint& c) {
    return c.col_idx == static_cast<int>(T::ColumnIndex::child_id) &&
           c.op == FilterOp::kEq;
  });
  PERFETTO_DCHECK(it != cs.end());
  const auto& slice = context_->storage->slice_table();

  uint32_t child_id = static_cast<uint32_t>(it->value.AsLong());
  auto start_row = slice.id().IndexOf(S::Id(child_id));
  // The query gave an invalid ID that doesn't exist in the slice table.
  if (!start_row) {
    // TODO(nuskos): Question for lalitm Should be return an empty table here?
    // Currently when you search for a row that doesn't exist you get a "SQL
    // error: constraint failed" error returned. I tried to figure out the
    // proper way to create an empty table but it didn't seem trivial. Perhaps a
    // Apply a all false bitVector (returns empty table and then copy it?)
    return nullptr;
  }

  // Build up all the parents row ids, and a new column that includes the
  // constraint.
  std::unique_ptr<NullableVector<uint32_t>> child_ids(
      new NullableVector<uint32_t>());
  BitVector ids;
  ids.Resize(slice.row_count());

  auto maybe_parent_id = slice.parent_id()[*start_row];
  while (maybe_parent_id) {
    ids.Set(maybe_parent_id.value().value);
    child_ids->Append(child_id);
    // Update the loop variable by looking up the next parent_id.
    maybe_parent_id = slice.parent_id()[*slice.id().IndexOf(*maybe_parent_id)];
  }
  return std::unique_ptr<Table>(
      new Table(slice.Apply(RowMap(std::move(ids)))
                    .ExtendWithColumn("child_id", std::move(child_ids),
                                      TypedColumn<uint32_t>::default_flags() |
                                          TypedColumn<uint32_t>::kHidden)));
}

Table::Schema AncestorSliceGenerator::CreateSchema() {
  return tables::AncestorSliceTable::Schema();
}

std::string AncestorSliceGenerator::TableName() {
  return "ancestor_slice";
}

uint32_t AncestorSliceGenerator::EstimateRowCount() {
  return 1;
}
}  // namespace trace_processor
}  // namespace perfetto
