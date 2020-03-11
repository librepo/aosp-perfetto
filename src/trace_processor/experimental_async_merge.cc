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

#include "src/trace_processor/experimental_async_merge.h"

namespace perfetto {
namespace trace_processor {

ExperimentalAsyncMerge::ExperimentalAsyncMerge(
    const tables::SliceTable& table)
    : slice_table_(&table) {}
ExperimentalAsyncMerge::~ExperimentalAsyncMerge() = default;

Table::Schema ExperimentalAsyncMerge::CreateSchema() {
  Table::Schema schema = tables::SliceTable::Schema();
  schema.columns.emplace_back(
      Table::Schema::Column{"layout_depth", SqlValue::Type::kLong, false /* is_id */,
                            false /* is_sorted */, false /* is_hidden */});
  return schema;
}

std::string ExperimentalAsyncMerge::TableName() {
  return "experimental_async_merge";
}

uint32_t ExperimentalAsyncMerge::EstimateRowCount() {
  return slice_table_->row_count();
}

util::Status ExperimentalAsyncMerge::ValidateConstraints(
    const QueryConstraints&) {
  return util::OkStatus();
}

Table* ExperimentalAsyncMerge::ComputeTable(
    const std::vector<Constraint>& cs,
    const std::vector<Order>&) {

  std::vector<Constraint> track_id_constraints;
  for (const Constraint& c : cs) {
    PERFETTO_ELOG("%d %d %d", c.col_idx, c.op);
    if (c.col_idx == 3u) {
      track_id_constraints.push_back(c);
    }
  }

  auto table = slice_table_->Filter(track_id_constraints);

  // We structure the code the following way (instead of just resetting the
  // unique_ptr fields) to ensure that we don't hold onto a pointer to the
  // sparsevector in the table after freeing the sparsevector.
  std::unique_ptr<SparseVector<int64_t>> layout_depth_column(
      new SparseVector<int64_t>(ComputeLayoutDepthColumn(table)));
  slice_with_layout_depth_table_.reset(new Table(table.ExtendWithColumn(
      "layout_depth", layout_depth_column.get(), TypedColumn<int64_t>::default_flags())));
  layout_depth_column_ = std::move(layout_depth_column);
  return slice_with_layout_depth_table_.get();
}

// static
SparseVector<int64_t> ExperimentalAsyncMerge::ComputeLayoutDepthColumn(
      const Table& table) {

  SparseVector<int64_t> col;

  uint32_t layout_depth = 0;
  for (uint32_t i = 0; i < table.row_count(); ++i) {
    // TrackId track_id = table.track_id()[i];
    // int64_t ts = table.ts()[i];
    // uint32_t depth = table.depth()[i];
    col.Append(layout_depth++);
  }

  return col;
}



}  // namespace trace_processor
}  // namespace perfetto

