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

#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_parser.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/sqlite/sql_source.h"
#include "src/trace_processor/sqlite/sqlite_tokenizer.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

using Token = SqliteTokenizer::Token;
using Statement = PerfettoSqlParser::Statement;

enum class State {
  kStmtStart,
  kCreate,
  kCreateOr,
  kCreateOrReplace,
  kCreateOrReplacePerfetto,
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
  return t.token_type == SqliteTokenType::TK_GENERIC_KEYWORD &&
         KeywordEqual(keyword, t.str);
}

bool TokenIsCustomKeyword(std::string_view keyword, SqliteTokenizer::Token t) {
  return t.token_type == SqliteTokenType::TK_ID && KeywordEqual(keyword, t.str);
}

}  // namespace

PerfettoSqlParser::PerfettoSqlParser(SqlSource sql)
    : sql_(std::move(sql)), tokenizer_(sql_.sql().c_str()) {}

bool PerfettoSqlParser::Next() {
  PERFETTO_DCHECK(status_.ok());

  State state = State::kStmtStart;
  const char* non_space_ptr = nullptr;
  for (Token token = tokenizer_.Next();; token = tokenizer_.Next()) {
    // Space should always be completely ignored by any logic below as it will
    // never change the current state in the state machine.
    if (token.token_type == SqliteTokenType::TK_SPACE) {
      continue;
    }

    if (token.IsTerminal()) {
      // If we have a non-space character we've seen, just return all the stuff
      // after that point.
      if (non_space_ptr) {
        uint32_t offset_of_non_space =
            static_cast<uint32_t>(non_space_ptr - sql_.sql().c_str());
        uint32_t chars_since_non_space =
            static_cast<uint32_t>(tokenizer_.ptr() - non_space_ptr);
        statement_ =
            SqliteSql{sql_.Substr(offset_of_non_space, chars_since_non_space)};
        return true;
      }
      // This means we've seen a semi-colon without any non-space content. Just
      // try and find the next statement as this "statement" is a noop.
      if (token.token_type == SqliteTokenType::TK_SEMI) {
        continue;
      }
      // This means we've reached the end of the SQL.
      PERFETTO_DCHECK(token.str.empty());
      return false;
    }

    // If we've not seen a space character, keep track of the current position.
    if (!non_space_ptr) {
      non_space_ptr = token.str.data();
    }

    switch (state) {
      case State::kPassthrough:
        break;
      case State::kStmtStart:
        state = TokenIsSqliteKeyword("create", token) ? State::kCreate
                                                      : State::kPassthrough;
        break;
      case State::kCreate:
        if (TokenIsSqliteKeyword("trigger", token)) {
          // TODO(lalitm): add this to the "errors" documentation page
          // explaining why this is the case.
          base::StackString<1024> err(
              "Creating triggers are not supported by trace processor.");
          return ErrorAtToken(token, err.c_str());
        }
        if (TokenIsCustomKeyword("perfetto", token)) {
          state = State::kCreatePerfetto;
        } else if (TokenIsSqliteKeyword("or", token)) {
          state = State::kCreateOr;
        } else {
          state = State::kPassthrough;
        }
        break;
      case State::kCreateOr:
        state = TokenIsSqliteKeyword("replace", token) ? State::kCreateOrReplace
                                                       : State::kPassthrough;
        break;
      case State::kCreateOrReplace:
        state = TokenIsCustomKeyword("perfetto", token)
                    ? State::kCreateOrReplacePerfetto
                    : State::kPassthrough;
        break;
      case State::kCreateOrReplacePerfetto:
      case State::kCreatePerfetto:
        if (TokenIsCustomKeyword("function", token)) {
          return ParseCreatePerfettoFunction(state ==
                                             State::kCreateOrReplacePerfetto);
        }
        if (TokenIsSqliteKeyword("table", token)) {
          return ParseCreatePerfettoTable();
        }
        if (TokenIsCustomKeyword("macro", token)) {
          return ParseCreatePerfettoMacro(state ==
                                          State::kCreateOrReplacePerfetto);
        }
        base::StackString<1024> err(
            "Expected 'FUNCTION', 'TABLE' or 'MACRO' after 'CREATE PERFETTO', "
            "received '%*s'.",
            static_cast<int>(token.str.size()), token.str.data());
        return ErrorAtToken(token, err.c_str());
    }
  }
}

bool PerfettoSqlParser::RegisterMacro(CreateMacro macro) {
  if (auto it = macros_.Find(macro.name.sql()); it) {
    if (!macro.replace) {
      status_ = base::ErrStatus("Macro named %s already exists",
                                macro.name.sql().c_str());
      return false;
    }
    *it = std::move(macro);
    return true;
  }
  auto it_and_inserted = macros_.Insert(macro.name.sql(), std::move(macro));
  PERFETTO_CHECK(it_and_inserted.second);
  return true;
}

bool PerfettoSqlParser::ParseCreatePerfettoTable() {
  Token table_name = tokenizer_.NextNonWhitespace();
  if (table_name.token_type != SqliteTokenType::TK_ID) {
    base::StackString<1024> err("Invalid table name %.*s",
                                static_cast<int>(table_name.str.size()),
                                table_name.str.data());
    return ErrorAtToken(table_name, err.c_str());
  }
  std::string name(table_name.str);

  auto token = tokenizer_.NextNonWhitespace();
  if (!TokenIsSqliteKeyword("as", token)) {
    base::StackString<1024> err(
        "Expected 'AS' after table_name, received "
        "%*s.",
        static_cast<int>(token.str.size()), token.str.data());
    return ErrorAtToken(token, err.c_str());
  }

  Token first = tokenizer_.NextNonWhitespace();
  Token tok = tokenizer_.NextTerminal();
  statement_ = CreateTable{std::move(name), Substr(first, tok)};
  return true;
}

bool PerfettoSqlParser::ParseCreatePerfettoFunction(bool replace) {
  std::string prototype;
  Token function_name = tokenizer_.NextNonWhitespace();
  if (function_name.token_type != SqliteTokenType::TK_ID) {
    // TODO(lalitm): add a link to create function documentation.
    base::StackString<1024> err("Invalid function name %.*s",
                                static_cast<int>(function_name.str.size()),
                                function_name.str.data());
    return ErrorAtToken(function_name, err.c_str());
  }
  prototype.append(function_name.str);

  // TK_LP == '(' (i.e. left parenthesis).
  if (Token lp = tokenizer_.NextNonWhitespace();
      lp.token_type != SqliteTokenType::TK_LP) {
    // TODO(lalitm): add a link to create function documentation.
    return ErrorAtToken(lp, "Malformed function prototype: '(' expected");
  }

  prototype.push_back('(');
  if (!ParseArgumentDefinitions(&prototype)) {
    return false;
  }
  prototype.push_back(')');

  if (Token returns = tokenizer_.NextNonWhitespace();
      !TokenIsCustomKeyword("returns", returns)) {
    // TODO(lalitm): add a link to create function documentation.
    return ErrorAtToken(returns, "Expected keyword 'returns'");
  }

  Token ret_token = tokenizer_.NextNonWhitespace();
  std::string ret;
  bool table_return = TokenIsSqliteKeyword("table", ret_token);
  if (table_return) {
    if (Token lp = tokenizer_.NextNonWhitespace();
        lp.token_type != SqliteTokenType::TK_LP) {
      // TODO(lalitm): add a link to create function documentation.
      return ErrorAtToken(lp, "Malformed table return: '(' expected");
    }
    // Table function return.
    if (!ParseArgumentDefinitions(&ret)) {
      return false;
    }
  } else if (ret_token.token_type != SqliteTokenType::TK_ID) {
    // TODO(lalitm): add a link to create function documentation.
    return ErrorAtToken(ret_token, "Invalid return type");
  } else {
    // Scalar function return.
    ret = ret_token.str;
  }

  if (Token as_token = tokenizer_.NextNonWhitespace();
      !TokenIsSqliteKeyword("as", as_token)) {
    // TODO(lalitm): add a link to create function documentation.
    return ErrorAtToken(as_token, "Expected keyword 'as'");
  }

  Token first = tokenizer_.NextNonWhitespace();
  Token tok = tokenizer_.NextTerminal();
  statement_ = CreateFunction{replace, std::move(prototype), std::move(ret),
                              Substr(first, tok), table_return};
  return true;
}

bool PerfettoSqlParser::ParseCreatePerfettoMacro(bool replace) {
  Token name = tokenizer_.NextNonWhitespace();
  if (name.token_type != SqliteTokenType::TK_ID) {
    // TODO(lalitm): add a link to create macro documentation.
    base::StackString<1024> err("Invalid macro name %.*s",
                                static_cast<int>(name.str.size()),
                                name.str.data());
    return ErrorAtToken(name, err.c_str());
  }

  // TK_LP == '(' (i.e. left parenthesis).
  if (Token lp = tokenizer_.NextNonWhitespace();
      lp.token_type != SqliteTokenType::TK_LP) {
    // TODO(lalitm): add a link to create macro documentation.
    return ErrorAtToken(lp, "Malformed macro prototype: '(' expected");
  }

  SqliteTokenType expectation = SqliteTokenType::TK_ID;
  std::vector<std::string> args;
  for (Token tok = tokenizer_.Next();; tok = tokenizer_.Next()) {
    if (tok.token_type == SqliteTokenType::TK_RP) {
      break;
    }
    if (tok.token_type == SqliteTokenType::TK_SPACE) {
      continue;
    }
    if (tok.token_type != expectation) {
      // TODO(lalitm): add a link to create macro documentation.
      return ErrorAtToken(
          tok,
          "Malformed macro prototype: only arguments and commas are allowed");
    }
    if (tok.token_type == SqliteTokenType::TK_COMMA) {
      expectation = SqliteTokenType::TK_ID;
      continue;
    }
    PERFETTO_CHECK(tok.token_type == SqliteTokenType::TK_ID);
    args.emplace_back(tok.str);
    expectation = SqliteTokenType::TK_COMMA;
  }

  if (Token as_token = tokenizer_.NextNonWhitespace();
      !TokenIsSqliteKeyword("as", as_token)) {
    // TODO(lalitm): add a link to create macro documentation.
    return ErrorAtToken(as_token, "Expected keyword 'as'");
  }

  Token first = tokenizer_.NextNonWhitespace();
  Token tok = tokenizer_.NextTerminal();
  statement_ =
      CreateMacro{replace, Substr(name), std::move(args), Substr(first, tok)};
  return true;
}

bool PerfettoSqlParser::ParseArgumentDefinitions(std::string* str) {
  for (Token tok = tokenizer_.Next();; tok = tokenizer_.Next()) {
    if (tok.token_type == SqliteTokenType::TK_RP) {
      return true;
    }
    if (tok.token_type == SqliteTokenType::TK_SPACE) {
      str->append(" ");
      continue;
    }
    if (tok.token_type != SqliteTokenType::TK_ID &&
        tok.token_type != SqliteTokenType::TK_COMMA) {
      if (tok.token_type == SqliteTokenType::TK_GENERIC_KEYWORD) {
        base::StackString<1024> err(
            "Malformed function prototype: %.*s is a SQL keyword so cannot "
            "appear in a function prototype",
            static_cast<int>(tok.str.size()), tok.str.data());
        return ErrorAtToken(tok, err.c_str());
      }
      // TODO(lalitm): add a link to create function documentation.
      return ErrorAtToken(tok, "')', ',', name or type expected");
    }
    str->append(tok.str);
  }
}

bool PerfettoSqlParser::ErrorAtToken(const SqliteTokenizer::Token& token,
                                     const char* error) {
  uint32_t offset = static_cast<uint32_t>(token.str.data() - sql_.sql().data());
  std::string traceback = sql_.AsTraceback(offset);
  status_ = base::ErrStatus("%s%s", traceback.c_str(), error);
  return false;
}

SqlSource PerfettoSqlParser::Substr(const SqliteTokenizer::Token& token) {
  uint32_t offset = static_cast<uint32_t>(token.str.data() - sql_.sql().data());
  uint32_t len = static_cast<uint32_t>(token.str.size());
  return sql_.Substr(offset, len);
}

SqlSource PerfettoSqlParser::Substr(const SqliteTokenizer::Token& start,
                                    const SqliteTokenizer::Token& end) {
  uint32_t offset = static_cast<uint32_t>(start.str.data() - sql_.sql().data());
  uint32_t len = static_cast<uint32_t>(end.str.data() - start.str.data());
  return sql_.Substr(offset, len);
}

}  // namespace trace_processor
}  // namespace perfetto
