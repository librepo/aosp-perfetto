/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include <ctype.h>
#include <algorithm>
#include <cctype>
#include <iterator>
#include <string_view>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/sqlite/scoped_db.h"
#include "src/trace_processor/sqlite/sqlite_engine.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

bool LowerEqual(char a, char b) {
  return tolower(a) == tolower(b);
}

#define ASSIGN_OR_RETURN(var, expr)      \
  do {                                   \
    auto status_or = (expr);             \
    RETURN_IF_ERROR(status_or.status()); \
    var = std::move(status_or.value());  \
  } while (false)

#define EXPECT_KEYWORD(reader, expected)                                  \
  do {                                                                    \
    std::string_view k;                                                   \
    std::string_view expected_sv = expected;                              \
    ASSIGN_OR_RETURN(k, (reader).ReadWord());                             \
    if (!std::equal(k.begin(), k.end(), expected_sv.begin(),              \
                    expected_sv.end(), LowerEqual)) {                     \
      return base::ErrStatus("Expected keyword %s received %s", expected, \
                             std::string(k).data());                      \
    }                                                                     \
  } while (false)

std::string_view GetStartPerfettoSqlStatement(const char* stmt,
                                              int raw_kw_offset) {
  uint32_t perfetto_kw_offset = static_cast<uint32_t>(raw_kw_offset);
  std::string_view stmt_sv(stmt);
  std::string_view before_kw = stmt_sv.substr(0, perfetto_kw_offset);

  auto it = std::find_if_not(before_kw.rbegin(), before_kw.rend(), isspace);
  it = std::find_if(it, before_kw.rend(), isspace);
  if (it == before_kw.rend()) {
    return stmt;
  }

  size_t pos = before_kw.size() - 1 -
               static_cast<size_t>(std::distance(before_kw.rbegin(), it));
  return stmt_sv.substr(pos + 1);
}

class TokenReader {
 public:
  explicit TokenReader(std::string_view sql) : fragment_(sql) {}

  base::StatusOr<std::string_view> ReadWord() {
    auto b_it = std::find_if_not(fragment_.begin(), fragment_.end(), isspace);
    auto e_it = std::find_if(b_it, fragment_.end(), isspace);
    if (e_it == fragment_.end()) {
      return base::ErrStatus("Reached end of SQL while expecting keyword");
    }
    return ReadAndForward(b_it, e_it);
  }

  base::StatusOr<std::string_view> ReadPrototype() {
    auto b_it = std::find_if_not(fragment_.begin(), fragment_.end(), isspace);
    auto e_it = std::find(b_it, fragment_.end(), ')');
    if (e_it == fragment_.end()) {
      return base::ErrStatus("Reached end of SQL while expecting prototype");
    }
    return ReadAndForward(b_it, e_it + 1);
  }

  std::string_view TrimAndRemaining() {
    auto b_it = std::find_if_not(fragment_.begin(), fragment_.end(), isspace);
    return ReadAndForward(b_it, fragment_.end());
  }

 private:
  std::string_view ReadAndForward(std::string_view::const_iterator b_it,
                                  std::string_view::const_iterator e_it) {
    uint32_t b_idx =
        static_cast<uint32_t>(std::distance(fragment_.begin(), b_it));
    uint32_t size = static_cast<uint32_t>(std::distance(b_it, e_it));
    std::string_view keyword = fragment_.substr(b_idx, size);
    fragment_ = fragment_.substr(b_idx + size);
    return keyword;
  }

  std::string_view fragment_;
};

}  // namespace

PerfettoSqlEngine::PerfettoSqlEngine(SqliteEngine* engine) : engine_(engine) {}

base::StatusOr<ScopedStmt> PerfettoSqlEngine::PrepareStatement(
    const char* sql,
    const char** tail_sql) {
  ScopedStmt cur_stmt;
  base::StatusOr<ScopedStmt> sqlite_stmt =
      engine_->PrepareStatement(sql, tail_sql);
  if (sqlite_stmt.status().ok()) {
    return sqlite_stmt;
  }

  // Parsing as an SQLite statement did not work but maybe we can parse it as
  // a PerfettoSQL statement. All PerfettoSQL statements have the form:
  // <CREATE|DROP|...> PERFETTO <TABLE|FUNCTION|...> <args> AS <SQLite SQL>
  //
  // This means if this is a PerfettoSQL statement, the following points should
  // hold:
  // 1. The SQLite error offset should point to "PERFETTO".
  // 2. The keyword immediately before "PERFETTO" should be valid and the start
  //    of the statement.
  // 3. |rem_sql| should point to whitespace character after "PERFETTO".

  // First, let's verify that we actually point to "PERFETTO" in the offset.
  int offset = sqlite3_error_offset(engine_->db());

  // If there's no offset, this cannot be a syntax error.
  if (offset == -1) {
    return sqlite_stmt.status();
  }

  // If this a valid PerfettoSQL statement, we should be pointing to the "P" in
  // "PERFETTO" right now. Verify this is the case.
  TokenReader perfetto_reader(
      std::string_view(sql).substr(static_cast<uint32_t>(offset)));
  auto maybe_perfetto = perfetto_reader.ReadWord();
  if (!maybe_perfetto.ok() || maybe_perfetto.value() != "PERFETTO") {
    return sqlite_stmt.status();
  }

  // Scroll back one keyword to find the start of the statement.
  TokenReader reader(GetStartPerfettoSqlStatement(sql, offset));
  EXPECT_KEYWORD(reader, "CREATE");
  EXPECT_KEYWORD(reader, "PERFETTO");
  EXPECT_KEYWORD(reader, "FUNCTION");

  base::StatusOr<std::string_view> prototype_or = reader.ReadPrototype();
  RETURN_IF_ERROR(prototype_or.status());
  std::string prototype(prototype_or.value());

  EXPECT_KEYWORD(reader, "RETURNS");

  base::StatusOr<std::string_view> return_type_or = reader.ReadWord();
  RETURN_IF_ERROR(prototype_or.status());
  std::string return_type(return_type_or.value());

  EXPECT_KEYWORD(reader, "AS");

  std::string fn_sql;
  {
    base::StatusOr<ScopedStmt> stmt =
        engine_->PrepareStatement(reader.TrimAndRemaining().data(), tail_sql);
    RETURN_IF_ERROR(stmt.status());
    fn_sql = sqlite3_sql(stmt->get());
  }

  const char* temp_tail = nullptr;
  base::StatusOr<ScopedStmt> create_stmt = engine_->PrepareStatement(
      "SELECT CREATE_FUNCTION(?, ?, ?) AS created_fn;", &temp_tail);
  RETURN_IF_ERROR(create_stmt.status());

  int res = sqlite3_bind_text(create_stmt->get(), 1, prototype.c_str(), -1,
                              sqlite_utils::kSqliteTransient);
  PERFETTO_CHECK(res == SQLITE_OK);

  res = sqlite3_bind_text(create_stmt->get(), 2, return_type.c_str(), -1,
                          sqlite_utils::kSqliteTransient);
  PERFETTO_CHECK(res == SQLITE_OK);

  res = sqlite3_bind_text(create_stmt->get(), 3, fn_sql.c_str(), -1,
                          sqlite_utils::kSqliteTransient);
  PERFETTO_CHECK(res == SQLITE_OK);

  return create_stmt;
}

}  // namespace trace_processor
}  // namespace perfetto
