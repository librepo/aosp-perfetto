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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_DYNAMIC_TABLES_H_
#define SRC_TRACE_PROCESSOR_SQLITE_DYNAMIC_TABLES_H_

#include "src/trace_processor/sqlite/db_sqlite_table.h"

#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class ExperimentalCounterDurGenerator
    : public DbSqliteTable::DynamicTableGenerator {
 public:
  ExperimentalCounterDurGenerator(const tables::CounterTable& table);
  virtual ~ExperimentalCounterDurGenerator() override;

  Table::Schema CreateSchema() override {
    Table::Schema schema = tables::CounterTable::Schema();
    schema.columns.emplace_back(
        Table::Schema::Column{"dur", SqlValue::Type::kLong, false /* is_id */,
                              false /* is_sorted */, false /* is_hidden */});
    return schema;
  }

  std::string TableName() override { return "experimental_counter_dur"; }

  uint32_t EstimateRowCount() override { return counter_table_->row_count(); }

  util::Status ValidateConstraints(const QueryConstraints&) override {
    return util::OkStatus();
  }

  Table* ComputeTable(const std::vector<Constraint>&,
                      const std::vector<Order>&) override {
    // We structure the code the following way (instead of just resetting the
    // unique_ptr fields) to ensure that we don't hold onto a pointer to the
    // sparsevector in the table after freeing the sparsevector.
    std::unique_ptr<SparseVector<int64_t>> dur_column(
        new SparseVector<int64_t>(ComputeDurColumn(*counter_table_)));
    counter_with_dur_table_.reset(
        new Table(counter_with_dur_table_->ExtendWithColumn(
            "dur", dur_column.get(), TypedColumn<int64_t>::default_flags())));
    dur_column_ = std::move(dur_column);
    return counter_with_dur_table_.get();
  }

  // static for testing
  static SparseVector<int64_t> ComputeDurColumn(
      const tables::CounterTable& table);

 private:
  const tables::CounterTable* counter_table_ = nullptr;
  std::unique_ptr<Table> counter_with_dur_table_;
  std::unique_ptr<SparseVector<int64_t>> dur_column_;
};

class ExperimentalFlamegraphGenerator
    : public DbSqliteTable::DynamicTableGenerator {
 public:
  struct InputValues {
    int64_t ts;
    UniquePid upid;
    std::string profile_type;
  };

  ExperimentalFlamegraphGenerator(TraceProcessorContext* context);
  virtual ~ExperimentalFlamegraphGenerator() override;

  Table::Schema CreateSchema() override {
    return tables::ExperimentalFlamegraphNodesTable::Schema();
  }

  std::string TableName() override { return "experimental_flamegraph"; }

  uint32_t EstimateRowCount() override {
    // TODO(lalitm): return a better estimate here when possible.
    return 1024;
  }

  util::Status ValidateConstraints(const QueryConstraints&) override;

  Table* ComputeTable(const std::vector<Constraint>& cs,
                      const std::vector<Order>& ob) override;

 private:
  std::unique_ptr<tables::ExperimentalFlamegraphNodesTable> table_;
  TraceProcessorContext* context_;
};

class DescribeSliceGenerator : public DbSqliteTable::DynamicTableGenerator {
 public:
  struct InputValues {
    uint32_t slice_id_value;
  };

  DescribeSliceGenerator(TraceProcessorContext* context);
  virtual ~DescribeSliceGenerator() override;

  Table::Schema CreateSchema() override {
    return tables::DescribeSliceTable::Schema();
  }

  std::string TableName() override { return "describe_slice"; }

  uint32_t EstimateRowCount() override { return 1; }

  util::Status ValidateConstraints(const QueryConstraints&) override;

  Table* ComputeTable(const std::vector<Constraint>& cs,
                      const std::vector<Order>& ob) override;

 private:
  std::unique_ptr<tables::DescribeSliceTable> table_;
  TraceProcessorContext* context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_DYNAMIC_TABLES_H_
