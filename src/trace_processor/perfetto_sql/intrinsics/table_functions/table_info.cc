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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/table_info.h"

#include <memory>
#include <set>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/tables/slice_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace tables {

PerfettoTableInfoTable::~PerfettoTableInfoTable() = default;

}  // namespace tables

TableInfo::TableInfo(TraceStorage* storage, const PerfettoSqlEngine* engine)
    : storage_(storage), engine_(engine) {}

base::Status TableInfo::ValidateConstraints(const QueryConstraints&) {
  return base::ErrStatus("Failed to find required constraints");
}

base::Status TableInfo::ComputeTable(const std::vector<Constraint>& cs,
                                     const std::vector<Order>&,
                                     const BitVector&,
                                     std::unique_ptr<Table>& table_return) {
  if (cs.size() != 1) {
    return base::ErrStatus("perfetto_table_info takes exactly one value");
  }
  Constraint c = cs.front();
  if (c.value.type != SqlValue::kString) {
    return base::ErrStatus("perfetto_table_info takes text value");
  }
  std::string table_name = c.value.AsString();
  tables::PerfettoTableInfoTable t(storage_->mutable_string_pool());
  tables::PerfettoTableInfoTable::Row row;
  auto x = storage_->mutable_string_pool()->InternString(table_name.c_str());
  row.col_type = x;
  row.name = x;
  row.nullable = 1;
  row.size = 1;
  row.sorted = 1;
  t.Insert(x);

  table_return = std::make_unique<Table>(std::move(t));

  base::ignore_result(engine_, storage_);
  return base::OkStatus();
}

Table::Schema TableInfo::CreateSchema() {
  return tables::PerfettoTableInfoTable::ComputeStaticSchema();
}

std::string TableInfo::TableName() {
  return tables::PerfettoTableInfoTable::Name();
}

uint32_t TableInfo::EstimateRowCount() {
  return 1;
}

}  // namespace trace_processor
}  // namespace perfetto
