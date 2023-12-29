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
#include <string>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto {
namespace trace_processor {
namespace tables {

PerfettoTableInfoTable::~PerfettoTableInfoTable() = default;

}  // namespace tables

namespace {
StringPool::Id ColumnTypeToStringPoolId(ColumnType type, StringPool* pool) {
  switch (type) {
    case ColumnType::kString:
      return pool->InternString("string");
    case ColumnType::kInt64:
      return pool->InternString("int64");
    case ColumnType::kInt32:
      return pool->InternString("int32");
    case ColumnType::kUint32:
      return pool->InternString("uint32");
    case ColumnType::kDouble:
      return pool->InternString("double");
    case ColumnType::kId:
      return pool->InternString("id");
    case ColumnType::kDummy:
      return pool->InternString("dummy");
  }
  PERFETTO_FATAL("For gcc");
}
}  // namespace

using TableInfoTable = tables::PerfettoTableInfoTable;

TableInfo::TableInfo(StringPool* string_pool, const PerfettoSqlEngine* engine)
    : string_pool_(string_pool), engine_(engine) {}

base::Status TableInfo::ValidateConstraints(const QueryConstraints& qc) {
  const auto& cs = qc.constraints();

  int column = static_cast<int>(TableInfoTable::ColumnIndex::table_name);
  auto id_fn = [column](const QueryConstraints::Constraint& c) {
    return c.column == column && sqlite_utils::IsOpEq(c.op);
  };
  bool has_id_cs = std::find_if(cs.begin(), cs.end(), id_fn) != cs.end();
  return has_id_cs ? base::OkStatus()
                   : base::ErrStatus("Failed to find required constraints");
}

base::Status TableInfo::ComputeTable(const std::vector<Constraint>& cs,
                                     const std::vector<Order>&,
                                     const BitVector&,
                                     std::unique_ptr<Table>& table_return) {
  uint32_t column = TableInfoTable::ColumnIndex::table_name;
  auto constraint_it =
      std::find_if(cs.begin(), cs.end(), [column](const Constraint& c) {
        return c.col_idx == column && c.op == FilterOp::kEq;
      });
  if (constraint_it == cs.end()) {
    return base::ErrStatus("no start id specified.");
  }

  if (constraint_it->value.type != SqlValue::kString) {
    return base::ErrStatus("perfetto_table_info takes text value");
  }

  std::string table_name = constraint_it->value.AsString();

  auto opt_table = engine_->FindRuntimeTable(table_name);
  if (!opt_table) {
    return base::ErrStatus("Table '%s' is not a Perfetto table.",
                           table_name.c_str());
  }

  auto table = std::make_unique<TableInfoTable>(string_pool_);
  auto table_name_id = string_pool_->InternString(table_name.c_str());
  for (const auto& col : opt_table.value()->columns()) {
    if (col.IsHidden()) {
      continue;
    }
    TableInfoTable::Row row;
    row.table_name = table_name_id;
    row.name = string_pool_->InternString(col.name());
    row.col_type = ColumnTypeToStringPoolId(col.col_type(), string_pool_);
    if (col.IsSetId()) {
      row.col_type = string_pool_->InternString("set id");
    }
    row.nullable = col.IsNullable();
    row.sorted = col.IsSorted();
    table->Insert(row);
  }

  table_return = std::move(table);
  return base::OkStatus();
}

Table::Schema TableInfo::CreateSchema() {
  return TableInfoTable::ComputeStaticSchema();
}

std::string TableInfo::TableName() {
  return TableInfoTable::Name();
}

uint32_t TableInfo::EstimateRowCount() {
  return 1;
}

}  // namespace trace_processor
}  // namespace perfetto
