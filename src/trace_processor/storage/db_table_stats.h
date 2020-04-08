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

#ifndef SRC_TRACE_PROCESSOR_STORAGE_DB_TABLE_STATS_H_
#define SRC_TRACE_PROCESSOR_STORAGE_DB_TABLE_STATS_H_

#include "perfetto/base/time.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/tables/macros.h"

namespace perfetto {
namespace trace_processor {

#define PERFETTO_TP_DB_TABLE_STATS_TABLE_DEF(NAME, PARENT, C) \
  NAME(DbTableStatsTable, "db_table_stats")                   \
  PERFETTO_TP_ROOT_TABLE(PARENT, C)                           \
  C(int64_t, ts, Column::Flag::kSorted)                       \
  C(int64_t, dur)                                             \
  C(StringPool::Id, db_table_name)                            \
  C(StringPool::Id, constraints_without_values)               \
  C(StringPool::Id, constraints)                              \
  C(StringPool::Id, orders)

PERFETTO_TP_TABLE(PERFETTO_TP_DB_TABLE_STATS_TABLE_DEF);

// Tracks the stats (e.g. time taken) of queries on db tables.
// Currently, this class is only used for db tables associated with SQLite
// (see DbSqliteTable).
class DbTableStatsTracker {
 public:
  class ScopedDur {
   public:
    ScopedDur(DbTableStatsTable* table, uint32_t row)
        : table_(table), row_(row) {}
    ~ScopedDur() {
      if (!table_)
        return;
      int64_t end_ts = base::GetWallTimeNs().count();
      int64_t dur = end_ts - table_->ts()[row_];
      table_->mutable_dur()->Set(row_, dur);
    }

    ScopedDur(ScopedDur&& other) {
      table_ = other.table_;
      row_ = other.row_;
      other.table_ = nullptr;
    }

   private:
    ScopedDur(const ScopedDur&) = delete;
    ScopedDur& operator=(const ScopedDur&) = delete;

    ScopedDur& operator=(ScopedDur&& other) = delete;

    DbTableStatsTable* table_ = nullptr;
    uint32_t row_ = 0;
  };

  DbTableStatsTracker(StringPool* pool, DbTableStatsTable* table)
      : pool_(pool), table_(table) {}

  ScopedDur ScopedQuery(const std::string& name,
                        const Table& table,
                        const std::vector<Constraint>& constraints,
                        const std::vector<Order>& orders) {
    std::string constraints_string;
    std::string constraints_without_values_string;

    for (const auto& c : constraints) {
      const char* col_name = table.GetColumn(c.col_idx).name();

      std::string op;
      switch (c.op) {
        case FilterOp::kEq:
          op = "=";
          break;
        case FilterOp::kNe:
          op = "!=";
          break;
        case FilterOp::kGe:
          op = ">=";
          break;
        case FilterOp::kGt:
          op = ">";
          break;
        case FilterOp::kLe:
          op = "<=";
          break;
        case FilterOp::kLt:
          op = "<";
          break;
        case FilterOp::kIsNull:
          op = " IS ";
          break;
        case FilterOp::kIsNotNull:
          op = " IS NOT ";
          break;
      }

      constraints_without_values_string.append(col_name);
      constraints_without_values_string.append(op);
      constraints_without_values_string.append(",");

      std::string value_string;
      switch (c.value.type) {
        case SqlValue::Type::kBytes:
          value_string = "<bytes>";
          break;
        case SqlValue::Type::kNull:
          value_string = "null";
          break;
        case SqlValue::Type::kLong:
          value_string = std::to_string(c.value.AsLong());
          break;
        case SqlValue::Type::kDouble:
          value_string = std::to_string(c.value.AsDouble());
          break;
        case SqlValue::Type::kString:
          value_string = c.value.AsString();
          break;
      }
      constraints_string.append(col_name);
      constraints_string.append(op);
      constraints_string.append(value_string);
      constraints_string.append(",");
    }

    std::string orders_string;
    for (const auto& o : orders) {
      orders_string.append(table.GetColumn(o.col_idx).name());
      orders_string.append(" ");
      orders_string.append(o.desc ? "desc" : "asc");
      orders_string.append(",");
    }

    // Remove the trailing commas.
    if (!constraints_without_values_string.empty()) {
      constraints_without_values_string.resize(
          constraints_without_values_string.size() - 1);
    }
    if (!constraints_string.empty())
      constraints_string.resize(constraints_string.size() - 1);
    if (!orders_string.empty())
      orders_string.resize(orders_string.size() - 1);

    DbTableStatsTable::Row row;
    row.ts = base::GetWallTimeNs().count();
    row.dur = -1;
    row.db_table_name = pool_->InternString(base::StringView(name));
    row.constraints = pool_->InternString(base::StringView(constraints_string));
    row.constraints_without_values = pool_->InternString(
        base::StringView(constraints_without_values_string));
    row.orders = pool_->InternString(base::StringView(orders_string));

    auto id_and_row = table_->Insert(row);
    return ScopedDur(table_, id_and_row.row);
  }

 private:
  StringPool* pool_ = nullptr;
  DbTableStatsTable* table_ = nullptr;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_STORAGE_DB_TABLE_STATS_H_
