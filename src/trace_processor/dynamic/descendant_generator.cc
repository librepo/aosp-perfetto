/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "src/trace_processor/dynamic/descendant_generator.h"

#include <memory>
#include <set>

#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace tables {

#define PERFETTO_TP_DESCENDANT_SLICE_TABLE_DEF(NAME, PARENT, C) \
  NAME(DescendantSliceTable, "descendant_slice")                \
  PARENT(PERFETTO_TP_SLICE_TABLE_DEF, C)                        \
  C(uint32_t, start_id, Column::Flag::kHidden)

PERFETTO_TP_TABLE(PERFETTO_TP_DESCENDANT_SLICE_TABLE_DEF);

#define PERFETTO_TP_DESCENDANT_SLICE_BY_STACK_TABLE_DEF(NAME, PARENT, C) \
  NAME(DescendantSliceByStackTable, "descendant_slice_by_stack")         \
  PARENT(PERFETTO_TP_SLICE_TABLE_DEF, C)                                 \
  C(int64_t, start_id, Column::Flag::kHidden)

PERFETTO_TP_TABLE(PERFETTO_TP_DESCENDANT_SLICE_BY_STACK_TABLE_DEF);

DescendantSliceTable::~DescendantSliceTable() = default;
DescendantSliceByStackTable::~DescendantSliceByStackTable() = default;

}  // namespace tables

namespace {

uint32_t GetConstraintColumnIndex(TraceProcessorContext* context) {
  return context->storage->slice_table().GetColumnCount();
}

template <typename ChildTable, typename ParentTable, typename ConstraintType>
std::unique_ptr<Table> ExtendWithStartId(ConstraintType constraint_id,
                                         const ParentTable& table,
                                         std::vector<uint32_t> parent_rows) {
  NullableVector<ConstraintType> start_ids;
  for (uint32_t i = 0; i < parent_rows.size(); ++i)
    start_ids.Append(constraint_id);
  return ChildTable::SelectAndExtendParent(&table, std::move(parent_rows),
                                           std::move(start_ids));
}

base::Status BuildDescendantsRowMap(const tables::SliceTable& slices,
                                    SliceId starting_id,
                                    std::vector<uint32_t>& rowmap_return) {
  auto start_row = slices.id().IndexOf(starting_id);
  // The query gave an invalid ID that doesn't exist in the slice table.
  if (!start_row) {
    return base::ErrStatus("no row with id %" PRIu32 "",
                           static_cast<uint32_t>(starting_id.value));
  }

  // All nested descendents must be on the same track, with a ts between
  // |start_id.ts| and |start_id.ts| + |start_id.dur|, and who's depth is larger
  // then |start_row|'s. So we just use Filter to select all relevant slices.
  RowMap rm = slices.FilterToRowMap(
      {slices.ts().ge(slices.ts()[*start_row]),
       slices.ts().le(slices.ts()[*start_row] + slices.dur()[*start_row]),
       slices.track_id().eq(slices.track_id()[*start_row].value),
       slices.depth().gt(slices.depth()[*start_row])});

  std::vector<uint32_t> rows;
  rows.reserve(rm.size());
  for (auto it = rm.IterateRows(); it; it.Next()) {
    rows.emplace_back(it.index());
  }
  rowmap_return = std::move(rows);
  return base::OkStatus();
}

}  // namespace

DescendantGenerator::DescendantGenerator(Descendant type,
                                         TraceProcessorContext* context)
    : type_(type), context_(context) {}

base::Status DescendantGenerator::ValidateConstraints(
    const QueryConstraints& qc) {
  const auto& cs = qc.constraints();

  int column = static_cast<int>(GetConstraintColumnIndex(context_));
  auto id_fn = [column](const QueryConstraints::Constraint& c) {
    return c.column == column && c.op == SQLITE_INDEX_CONSTRAINT_EQ;
  };
  bool has_id_cs = std::find_if(cs.begin(), cs.end(), id_fn) != cs.end();
  return has_id_cs ? base::OkStatus()
                   : base::ErrStatus("Failed to find required constraints");
}

base::Status DescendantGenerator::ComputeTable(
    const std::vector<Constraint>& cs,
    const std::vector<Order>&,
    const BitVector&,
    std::unique_ptr<Table>& table_return) {
  const auto& slices = context_->storage->slice_table();

  uint32_t column = GetConstraintColumnIndex(context_);
  auto constraint_it =
      std::find_if(cs.begin(), cs.end(), [column](const Constraint& c) {
        return c.col_idx == column && c.op == FilterOp::kEq;
      });
  PERFETTO_DCHECK(constraint_it != cs.end());
  if (constraint_it == cs.end() ||
      constraint_it->value.type != SqlValue::Type::kLong) {
    return base::ErrStatus("invalid start_id");
  }

  int64_t start_id = constraint_it->value.AsLong();
  uint32_t start_id_uint = static_cast<uint32_t>(start_id);
  switch (type_) {
    case Descendant::kSlice: {
      // Build up all the children row ids.
      std::vector<uint32_t> descendants;
      RETURN_IF_ERROR(BuildDescendantsRowMap(
          slices, tables::SliceTable::Id(start_id_uint), descendants));
      table_return = ExtendWithStartId<tables::DescendantSliceTable>(
          start_id_uint, slices, descendants);
      return base::OkStatus();
    }

    case Descendant::kSliceByStack: {
      std::vector<uint32_t> rows;
      auto slice_ids = slices.FilterToRowMap({slices.stack_id().eq(start_id)});
      for (auto id_it = slice_ids.IterateRows(); id_it; id_it.Next()) {
        auto slice_id = slices.id()[id_it.index()];
        std::vector<uint32_t> descs =
            std::move(*GetDescendantSlices(slices, slice_id));
        rows.insert(rows.end(), descs.begin(), descs.end());
      }
      table_return = ExtendWithStartId<tables::DescendantSliceByStackTable>(
          start_id, slices, std::move(rows));
      return base::OkStatus();
    }
  }
  return base::ErrStatus("unknown DescendantGenerator type");
}

Table::Schema DescendantGenerator::CreateSchema() {
  switch (type_) {
    case Descendant::kSlice:
      return tables::DescendantSliceTable::Schema();
    case Descendant::kSliceByStack:
      return tables::DescendantSliceByStackTable::Schema();
  }
  PERFETTO_FATAL("For GCC");
}

std::string DescendantGenerator::TableName() {
  switch (type_) {
    case Descendant::kSlice:
      return tables::DescendantSliceTable::Name();
    case Descendant::kSliceByStack:
      return tables::DescendantSliceByStackTable::Name();
  }
  PERFETTO_FATAL("For GCC");
}

uint32_t DescendantGenerator::EstimateRowCount() {
  return 1;
}

// static
base::Optional<std::vector<uint32_t>> DescendantGenerator::GetDescendantSlices(
    const tables::SliceTable& slices,
    SliceId slice_id) {
  std::vector<uint32_t> ret;
  auto status = BuildDescendantsRowMap(slices, slice_id, ret);
  if (!status.ok())
    return base::nullopt;
  return std::move(ret);
}

}  // namespace trace_processor
}  // namespace perfetto
