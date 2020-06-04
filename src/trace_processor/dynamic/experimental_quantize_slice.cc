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

#include "src/trace_processor/dynamic/experimental_quantize_slice.h"

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

namespace {

ExperimentalQuantizeSlice::InputValues GetFlamegraphInputValues(
    const std::vector<Constraint>& cs) {
  using T = tables::ExperimentalQuantizeSliceTable;

  auto quantum_fn = [](const Constraint& c) {
    return c.col_idx == static_cast<uint32_t>(T::ColumnIndex::quantum) &&
           c.op == FilterOp::kEq;
  };

  auto quantum_it = std::find_if(cs.begin(), cs.end(), quantum_fn);

  // We should always have valid iterators here because BestIndex should only
  // allow the constraint set to be chosen when we have an equality constraint
  // on both ts and upid.
  PERFETTO_CHECK(quantum_it != cs.end());

  uint32_t quantum = static_cast<uint32_t>(quantum_it->value.AsLong());
  return ExperimentalQuantizeSlice::InputValues{quantum};
}

}  // namespace

ExperimentalQuantizeSlice::ExperimentalQuantizeSlice(
    TraceProcessorContext* context)
    : context_(context) {}

ExperimentalQuantizeSlice::~ExperimentalQuantizeSlice() = default;

util::Status ExperimentalQuantizeSlice::ValidateConstraints(
    const QueryConstraints& qc) {
  using T = tables::ExperimentalQuantizeSliceTable;

  const auto& cs = qc.constraints();

  auto quantum_fn = [](const QueryConstraints::Constraint& c) {
    return c.column == static_cast<int>(T::ColumnIndex::quantum) &&
           c.op == SQLITE_INDEX_CONSTRAINT_EQ;
  };
  bool has_quantum_cs =
      std::find_if(cs.begin(), cs.end(), quantum_fn) != cs.end();

  return has_quantum_cs
             ? util::OkStatus()
             : util::ErrStatus("Failed to find required constraints");
}

std::unique_ptr<Table> ExperimentalQuantizeSlice::ComputeTable(
    const std::vector<Constraint>& cs,
    const std::vector<Order>&) {
  using QuantizeTable = tables::ExperimentalQuantizeSliceTable;
  using Idx = QuantizeTable::ColumnIndex;

  auto values = GetFlamegraphInputValues(cs);
  const auto& slice = context_->storage->slice_table();

  std::unique_ptr<QuantizeTable> table(
      new QuantizeTable(context_->storage->mutable_string_pool(), nullptr));
  struct Partition {
    int64_t track_id;
    int64_t depth;

    bool operator==(const Partition& p) const {
      return p.depth == depth && p.track_id == track_id;
    }
  };
  uint32_t current_row = 0;
  int64_t last_bucket = -1;

  struct Hasher {
    uint64_t operator()(const Partition& p) const {
      base::Hash hash;
      hash.Update(p.depth);
      hash.Update(p.track_id);
      return hash.digest();
    }
  };

  std::unordered_map<Partition, uint32_t, Hasher> partitions;
  for (auto it = slice.IterateRows(); it; it.Next()) {
    int64_t ts = it.Get(static_cast<uint32_t>(Idx::ts)).AsLong();
    int64_t dur = it.Get(static_cast<uint32_t>(Idx::dur)).AsLong();
    int64_t track_id = it.Get(static_cast<uint32_t>(Idx::track_id)).AsLong();
    int64_t depth = it.Get(static_cast<uint32_t>(Idx::depth)).AsLong();

    int64_t bucket = ts / (values.quantum * values.quantum);

    if (bucket != last_bucket) {
      std::vector<uint32_t> rows;
      for (auto p_it = partitions.begin(); p_it != partitions.end(); ++p_it) {
        rows.emplace_back(p_it->second);
      }
      std::sort(rows.begin(), rows.end(), [&slice](uint32_t a, uint32_t b) {
        return slice.ts()[a] < slice.ts()[b];
      });
      for (uint32_t row : rows) {
        table->Insert(QuantizeTable::Row{
            slice.ts()[row], slice.dur()[row], slice.track_id()[row],
            slice.category()[row], slice.name()[row], slice.depth()[row],
            slice.stack_id()[row], slice.parent_stack_id()[row],
            slice.parent_id()[row], slice.arg_set_id()[row], last_bucket,
            values.quantum});
      }
      partitions.clear();
    }

    auto partition_it = partitions.find({track_id, depth});
    if (partition_it == partitions.end() ||
        slice.dur()[partition_it->second] < dur) {
      partitions[{track_id, depth}] = current_row;
    }

    last_bucket = bucket;
    current_row++;
  }

  return std::move(table);
}

Table::Schema ExperimentalQuantizeSlice::CreateSchema() {
  return tables::ExperimentalQuantizeSliceTable::Schema();
}

std::string ExperimentalQuantizeSlice::TableName() {
  return "experimental_quantize_slice";
}

uint32_t ExperimentalQuantizeSlice::EstimateRowCount() {
  return context_->storage->slice_table().row_count();
}

}  // namespace trace_processor
}  // namespace perfetto
