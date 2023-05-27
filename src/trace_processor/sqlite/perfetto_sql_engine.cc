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

#include "src/trace_processor/sqlite/perfetto_sql_engine.h"
#include <string>
#include <variant>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/sqlite/db_sqlite_table.h"
#include "src/trace_processor/sqlite/perfetto_sql_parser.h"
#include "src/trace_processor/sqlite/scoped_db.h"
#include "src/trace_processor/sqlite/sqlite_engine.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/tp_metatrace.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

void IncrementCountForStmt(PerfettoSqlEngine::ExecutionResult* res) {
  res->statement_count++;

  // If the stmt is already done, it clearly didn't have any output.
  if (res->stmt.IsDone())
    return;

  sqlite3_stmt* stmt = res->stmt.sqlite_stmt();
  if (sqlite3_column_count(stmt) == 1) {
    sqlite3_value* value = sqlite3_column_value(stmt, 0);

    // If the "VOID" pointer associated to the return value is not null,
    // that means this is a function which is forced to return a value
    // (because all functions in SQLite have to) but doesn't actually
    // wait to (i.e. it wants to be treated like CREATE TABLE or similar).
    // Because of this, ignore the return value of this function.
    // See |WrapSqlFunction| for where this is set.
    if (sqlite3_value_pointer(value, "VOID") != nullptr) {
      return;
    }

    // If the statement only has a single column and that column is named
    // "suppress_query_output", treat it as a statement without output for
    // accounting purposes. This allows an escape hatch for cases where the
    // user explicitly wants to ignore functions as having output.
    if (strcmp(sqlite3_column_name(stmt, 0), "suppress_query_output") == 0) {
      return;
    }
  }

  // Otherwise, the statement has output and so increment the count.
  res->statement_count_with_output++;
}

base::Status ParserStatusToStatus(const base::Status& parser) {
  return parser;
}

base::Status SqliteStatusToStatus(const base::Status& sqlite,
                                  const std::string& all_sql,
                                  uint32_t global_offset) {
  if (sqlite.ok()) {
    return sqlite;
  }

  base::Status status = sqlite;
  auto opt_err_offset =
      status.GetPayload("perfetto.dev/sqlite_engine/error_offset");
  std::string sqlite_error_offset(opt_err_offset.value_or("0"));
  uint32_t offset =
      base::CStringToUInt32(sqlite_error_offset.c_str()).value_or(0);

  ssize_t new_lines =
      std::count(all_sql.data(), all_sql.data() + global_offset + offset, '\n');
  status.SetPayload("perfetto.dev/engine/traceback_frame_line",
                    std::to_string(new_lines + 1));

  size_t last_new_line = all_sql.rfind('\n', global_offset + offset);
  size_t line_start =
      last_new_line == std::string::npos ? 0 : last_new_line + 1;
  status.SetPayload("perfetto.dev/engine/traceback_frame_column",
                    std::to_string(global_offset + offset - line_start + 1));
  return status;
}

}  // namespace

PerfettoSqlEngine::PerfettoSqlEngine() : query_cache_(new QueryCache()) {}

void PerfettoSqlEngine::RegisterTable(const Table& table,
                                      const std::string& table_name) {
  DbSqliteTable::Context context{query_cache_.get(),
                                 DbSqliteTable::TableComputation::kStatic,
                                 &table, nullptr};
  engine_.RegisterVirtualTableModule<DbSqliteTable>(
      table_name, std::move(context), SqliteTable::kEponymousOnly, false);

  // Register virtual tables into an internal 'perfetto_tables' table.
  // This is used for iterating through all the tables during a database
  // export.
  char* insert_sql = sqlite3_mprintf(
      "INSERT INTO perfetto_tables(name) VALUES('%q')", table_name.c_str());
  char* error = nullptr;
  sqlite3_exec(engine_.db(), insert_sql, nullptr, nullptr, &error);
  sqlite3_free(insert_sql);
  if (error) {
    PERFETTO_ELOG("Error adding table to perfetto_tables: %s", error);
    sqlite3_free(error);
  }
}

void PerfettoSqlEngine::RegisterTableFunction(
    std::unique_ptr<TableFunction> fn) {
  std::string table_name = fn->TableName();
  DbSqliteTable::Context context{query_cache_.get(),
                                 DbSqliteTable::TableComputation::kDynamic,
                                 nullptr, std::move(fn)};
  engine_.RegisterVirtualTableModule<DbSqliteTable>(
      table_name, std::move(context), SqliteTable::kEponymousOnly, false);
}

base::StatusOr<PerfettoSqlEngine::ExecutionResult> PerfettoSqlEngine::Execute(
    const std::string& sql) {
  auto res = ExecuteUntilLastStatement(sql);
  RETURN_IF_ERROR(res.status());
  RETURN_IF_ERROR(res->stmt.StepUntilDone());
  res->stmt = SqliteEngine::PreparedStatement();
  return res;
}

base::StatusOr<PerfettoSqlEngine::ExecutionResult>
PerfettoSqlEngine::ExecuteUntilLastStatement(const std::string& all_sql) {
  // A SQL string can contain several statements. Some of them might be comment
  // only, e.g. "SELECT 1; /* comment */; SELECT 2;". Some statements can also
  // be PerfettoSQL statements which we need to transpile before execution or
  // execute without delegating to SQLite.
  //
  // The logic here is the following:
  //  - We parse the statement as a PerfettoSQL statement.
  //  - If the statement is actually an SQLite statement, we invoke PrepareStmt
  //  - If the statement is executable by trace processor directly, we perform
  //    the execution but also invoke PrepareStmt with a dummy statement. This
  //    is so the rest of trace processor (which expects to always receive a
  //    statement) continues working.
  //  - We step once to make sure side effects take effect.
  //  - If we encounter a valid statement afterwards, we step internally through
  //    all rows of the previous one. This ensures that any further side effects
  //    take hold *before* we step into the next statement.
  //  - Once no further statements are encountered, we return the prepared
  //    statement for the last valid statement.
  ExecutionResult res;
  PerfettoSqlParser parser(all_sql.c_str());
  for (auto r = parser.Next();; r = parser.Next()) {
    if (!r.ok()) {
      return ParserStatusToStatus(r.status());
    }

    // This means we have no further statements.
    if (std::holds_alternative<PerfettoSqlParser::Eof>(r.value())) {
      break;
    }

    // If none of the above matched, this must just be an SQL statement directly
    // executable by SQLite.
    auto* sql = std::get_if<PerfettoSqlParser::SqliteSql>(&r.value());
    PERFETTO_DCHECK(sql);

    // Try to get SQLite to prepare the statement.
    auto stmt_or = engine_.PrepareStatement(std::string(sql->sql));
    RETURN_IF_ERROR(
        SqliteStatusToStatus(stmt_or.status(), all_sql, sql->global_pos));
    SqliteEngine::PreparedStatement cur_stmt = std::move(stmt_or.value());

    // The only situation where we'd have an ok status but also no prepared
    // statement is if the SQL was a pure comment. However, the PerfettoSQL
    // parser should filter out such statements so this should never happen.
    PERFETTO_DCHECK(cur_stmt.sqlite_stmt());

    // Before stepping into |cur_stmt|, we need to finish iterating through
    // the previous statement so we don't have two clashing statements (e.g.
    // SELECT * FROM v and DROP VIEW v) partially stepped into.
    if (res.stmt.sqlite_stmt()) {
      RETURN_IF_ERROR(SqliteStatusToStatus(res.stmt.StepUntilDone(), all_sql,
                                           sql->global_pos));
    }

    // Propogate the current statement to the next iteration.
    res.stmt = std::move(cur_stmt);

    // Step the newly prepared statement once. This is considered to be
    // "executing" the statement.
    PERFETTO_DLOG("Executing statement: %s", res.stmt.sql());
    RETURN_IF_ERROR(SqliteStatusToStatus(res.stmt.Step().status(), all_sql,
                                         sql->global_pos));

    // Increment the neecessary counts for the statement.
    IncrementCountForStmt(&res);
  }

  // If we didn't manage to prepare a single statment, that means everything
  // in the SQL was treated as a comment.
  if (!res.stmt.sqlite_stmt())
    return base::ErrStatus("No valid SQL to run");

  // Update the output statment and column count.
  res.column_count =
      static_cast<uint32_t>(sqlite3_column_count(res.stmt.sqlite_stmt()));
  return std::move(res);
}

}  // namespace trace_processor
}  // namespace perfetto
