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

#include "src/trace_processor/sqlite/extend_table.h"

#include "src/trace_processor/sqlite/db_sqlite_table.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {

namespace {
base::StringView RemoveDelimiters(base::StringView arg) {
  if (arg.size() < 3) {
    return "";
  }
  if (arg.at(0) != '\'' || arg.at(arg.size() - 1) != '\'') {
    return "";
  }
  return arg.substr(1, arg.size() - 2);
}
}  // namespace

ExtendTable::ExtendTable(std::string table_name,
                         Schema schema,
                         DbSqliteTable::Context context)
    : DbSqliteTable(std::move(table_name),
                    std::move(schema),
                    std::move(context)) {}
ExtendTable::~ExtendTable() = default;

base::Status ExtendTable::Create(sqlite3*,
                                 std::string,
                                 Context context,
                                 int argc,
                                 const char* const* argv,
                                 std::unique_ptr<ExtendTable>& table) {
  // argv[0] - argv[2] are SQLite populated fields which are always present.
  if (argc < 6) {
    return base::ErrStatus("Too few args");
  }
  if (argc > 6) {
    return base::ErrStatus("Too many args");
  }

  const char* created_table_name_ptr = argv[2];
  base::StringView source_table_name = RemoveDelimiters(argv[3]);
  if (source_table_name.empty()) {
    return base::ErrStatus("Quote error");
  }

  const Table** table_ptr_ptr =
      context.map->Find(source_table_name.ToStdString());
  if (!table_ptr_ptr) {
    return base::ErrStatus("Unable to find table");
  }

  const Table* table_ptr = *table_ptr_ptr;
  PERFETTO_CHECK(table_ptr);

  base::StringView todo = argv[4];
  base::ignore_result(todo);

  base::StringView sql = RemoveDelimiters(argv[5]);
  if (sql.empty()) {
    return base::ErrStatus("Quote error");
  }

  auto it = context.trace_processor->ExecuteQuery(sql.ToStdString());
  RETURN_IF_ERROR(it.Status());

  if (it.GetColumnName(0) != "id") {
    return base::ErrStatus("First column has to be id");
  }

  BitVector bv(table_ptr->row_count());
  while (it.Next()) {
    base::Optional<uint32_t> row_number =
        table_ptr->GetIdColumnByName<BaseId>("id").IndexOf(
            BaseId{static_cast<uint32_t>(it.Get(0).AsLong())});
    if (!row_number) {
      return base::ErrStatus("Invalid id provided");
    }

    bv.Set(*row_number);
  }
  RETURN_IF_ERROR(it.Status());

  Table::Schema db_table_schema = table_ptr->ComputeSchema();

  DbSqliteTable::Context db_sqlite_context{
      nullptr, db_table_schema, DbSqliteTable::TableComputation::kOwned,
      nullptr, nullptr,         nullptr};
  db_sqlite_context.owned_table.reset(
      new Table(table_ptr->Apply(RowMap(std::move(bv)))));

  Schema schema = DbSqliteTable::ComputeSchema(table_ptr->ComputeSchema(),
                                               created_table_name_ptr);
  table.reset(new ExtendTable(created_table_name_ptr, std::move(schema),
                              std::move(db_sqlite_context)));
  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
