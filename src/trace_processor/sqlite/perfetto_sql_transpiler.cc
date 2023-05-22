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

#include "src/trace_processor/sqlite/perfetto_sql_transpiler.h"

#include <ctype.h>
#include <algorithm>
#include <cctype>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/sqlite/scoped_db.h"
#include "src/trace_processor/sqlite/sqlite_engine.h"
#include "src/trace_processor/sqlite/sqlite_tokenizer.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

using Token = SqliteTokenizer::Token;
enum class State {
  kStmtStart,
  kStmtEnd,
  kCreate,
  kCreatePerfetto,
  kPassthrough,
};

bool KeywordEqual(std::string_view expected, std::string_view actual) {
  PERFETTO_DCHECK(std::all_of(expected.begin(), expected.end(), islower));
  return std::equal(expected.begin(), expected.end(), actual.begin(),
                    actual.end(),
                    [](char a, char b) { return a == tolower(b); });
}

bool TokenIsSqliteKeyword(std::string_view keyword, SqliteTokenizer::Token t) {
  return t.token_type == TK_GENERIC_KEYWORD && KeywordEqual(keyword, t.str);
}

bool TokenIsCustomKeyword(std::string_view keyword, SqliteTokenizer::Token t) {
  return t.token_type == TK_ID && KeywordEqual(keyword, t.str);
}

bool TokenIsTerminal(SqliteTokenizer::Token t) {
  return t.token_type == TK_SEMI || t.str.empty();
}

}  // namespace

base::StatusOr<PerfettoSqlTranspiler::TranspileResult>
PerfettoSqlTranspiler::Transpile(const char* sql, const char** tail) {
  tokenizer_.Reset(sql);
  auto res = TranspileInternal();
  RETURN_IF_ERROR(res.status());
  *tail = tokenizer_.ptr();
  return res;
}

base::StatusOr<PerfettoSqlTranspiler::TranspileResult>
PerfettoSqlTranspiler::TranspileInternal() {
  std::string transpiled;
  State state = State::kStmtStart;
  while (state != State::kStmtEnd) {
    Token token = tokenizer_.Next();
    transpiled.append(token.str);

    // Space should always be completely ignored by the below as it will never
    // change the current state in the state machine.
    if (token.token_type == TK_SPACE) {
      continue;
    }

    switch (state) {
      case State::kPassthrough:
        state = TokenIsTerminal(token) ? State::kStmtEnd : State::kPassthrough;
        break;
      case State::kStmtStart:
        state = TokenIsSqliteKeyword("create", token) ? State::kCreate
                                                      : State::kPassthrough;
        break;
      case State::kCreate:
        if (TokenIsSqliteKeyword("trigger", token)) {
          // TODO(lalitm): add this to the "errors" documentation page
          // explaining why this is the case.
          return base::ErrStatus(
              "Creating triggers are not supported by trace processor.");
        }
        state = TokenIsCustomKeyword("perfetto", token) ? State::kCreatePerfetto
                                                        : State::kPassthrough;
        break;
      case State::kCreatePerfetto:
        if (TokenIsCustomKeyword("function", token)) {
          return TranspileCreatePerfettoFunction();
        }
        if (TokenIsSqliteKeyword("table", token)) {
          return TranspileCreatePerfettoTable();
        }
        return base::ErrStatus(
            "Expected 'function' or 'table' after 'create perfetto', received "
            "%*s.",
            static_cast<int>(token.str.size()), token.str.data());
      case State::kStmtEnd:
        PERFETTO_FATAL("Invalid state");
    }
  }
  return TranspileResult{std::move(transpiled), {}};
}

base::StatusOr<PerfettoSqlTranspiler::TranspileResult>
PerfettoSqlTranspiler::TranspileCreatePerfettoFunction() {
  std::string prototype;

  Token function_name = tokenizer_.NextIgnoringSpace();
  prototype.append(function_name.str);
  if (function_name.token_type != TK_ID) {
    // TODO(lalitm): add a link to create function documentation.
    return base::ErrStatus("Expected valid function name, received '%.*s'",
                           static_cast<int>(function_name.str.size()),
                           function_name.str.data());
  }

  Token lp = tokenizer_.NextIgnoringSpace();
  prototype.append(lp.str);
  if (lp.token_type != TK_LP) {
    // TODO(lalitm): add a link to create function documentation.
    return base::ErrStatus(
        "Expected '(' to start function prototype, received '%.*s'",
        static_cast<int>(lp.str.size()), lp.str.data());
  }

  for (;;) {
    Token tok = tokenizer_.Next();
    if (tok.token_type == TK_SPACE) {
      prototype.append(" ");
      continue;
    }
    prototype.append(tok.str);
    if (tok.token_type == TK_ID || tok.token_type == TK_COMMA) {
      continue;
    }
    if (tok.token_type == TK_RP) {
      break;
    }
    // TODO(lalitm): add a link to create function documentation.
    return base::ErrStatus(
        "Expected valid function prototype defintion, received '%.*s'",
        static_cast<int>(tok.str.size()), tok.str.data());
  }

  Token returns = tokenizer_.NextIgnoringSpace();
  if (!TokenIsCustomKeyword("returns", returns)) {
    // TODO(lalitm): add a link to create function documentation.
    return base::ErrStatus("Expected keyword 'returns', received '%.*s'",
                           static_cast<int>(returns.str.size()),
                           returns.str.data());
  }

  std::string return_type;
  Token ret_token = tokenizer_.NextIgnoringSpace();
  return_type.append(ret_token.str);
  if (ret_token.token_type != TK_ID) {
    // TODO(lalitm): add a link to create function documentation.
    return base::ErrStatus(
        "Expected valid function return type, received '%.*s'",
        static_cast<int>(ret_token.str.size()), ret_token.str.data());
  }

  Token as_token = tokenizer_.NextIgnoringSpace();
  if (!TokenIsSqliteKeyword("as", as_token)) {
    // TODO(lalitm): add a link to create function documentation.
    return base::ErrStatus("Expected keyword 'as', received '%.*s'",
                           static_cast<int>(as_token.str.size()),
                           as_token.str.data());
  }

  std::string sql;
  for (auto t = tokenizer_.NextIgnoringSpace(); !TokenIsTerminal(t);
       t = tokenizer_.Next()) {
    sql.append(t.str);
  }

  TranspileResult result;
  result.transpiled = "SELECT CREATE_FUNCTION(?, ?, ?);";
  result.bind_parameters = {prototype, return_type, sql};
  return result;
}

base::StatusOr<PerfettoSqlTranspiler::TranspileResult>
PerfettoSqlTranspiler::TranspileCreatePerfettoTable() {
  std::string prototype;

  Token table_name = tokenizer_.NextIgnoringSpace();
  prototype.append(table_name.str);
  if (table_name.token_type != TK_ID) {
    // TODO(lalitm): add a link to create table documentation.
    return base::ErrStatus("Expected valid table name, received '%.*s'",
                           static_cast<int>(table_name.str.size()),
                           table_name.str.data());
  }

  Token as_token = tokenizer_.NextIgnoringSpace();
  if (!TokenIsSqliteKeyword("as", as_token)) {
    // TODO(lalitm): add a link to create function documentation.
    return base::ErrStatus("Expected keyword 'as', received '%.*s'",
                           static_cast<int>(as_token.str.size()),
                           as_token.str.data());
  }

  std::string sql;
  for (auto t = tokenizer_.NextIgnoringSpace(); !TokenIsTerminal(t);
       t = tokenizer_.Next()) {
    sql.append(t.str);
  }

  static constexpr char kSqlTemplate[] =
      "CREATE VIRTUAL TABLE %.*s USING create_perfetto_table((%s));";

  TranspileResult result;
  result.transpiled.resize(table_name.str.size() + sql.size() + 1024);
  base::SprintfTrunc(result.transpiled.data(), result.transpiled.size(),
                     kSqlTemplate, static_cast<int>(table_name.str.size()),
                     table_name.str.data(), sql.c_str());
  return result;
}

}  // namespace trace_processor
}  // namespace perfetto
