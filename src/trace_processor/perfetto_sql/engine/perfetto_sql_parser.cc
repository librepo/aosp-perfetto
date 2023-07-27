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
#include <optional>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_preprocessor.h"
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

PerfettoSqlParser::PerfettoSqlParser(SqlSource source)
    : preprocessor_(std::move(source)),
      tokenizer_(SqlSource::FromTraceProcessorImplementation("")) {}

bool PerfettoSqlParser::Next() {
  PERFETTO_CHECK(status_.ok());

  if (!preprocessor_.NextStatement()) {
    status_ = preprocessor_.status();
    return false;
  }
  tokenizer_.Reset(preprocessor_.statement());

  State state = State::kStmtStart;
  for (Token tok = tokenizer_.NextNonWhitespace();;
       tok = tokenizer_.NextNonWhitespace()) {
    switch (state) {
      case State::kPassthrough:
        output_statement_ = SqliteSql{preprocessor_.statement()};
        return true;
      case State::kStmtStart:
        state = TokenIsSqliteKeyword("create", tok) ? State::kCreate
                                                    : State::kPassthrough;
        break;
      case State::kCreate:
        if (TokenIsSqliteKeyword("trigger", tok)) {
          // TODO(lalitm): add this to the "errors" documentation page
          // explaining why this is the case.
          base::StackString<1024> err(
              "Creating triggers are not supported by trace processor.");
          return ErrorAtToken(tok, err.c_str());
        }
        if (TokenIsCustomKeyword("perfetto", tok)) {
          state = State::kCreatePerfetto;
        } else if (TokenIsSqliteKeyword("or", tok)) {
          state = State::kCreateOr;
        } else {
          state = State::kPassthrough;
        }
        break;
      case State::kCreateOr:
        state = TokenIsSqliteKeyword("replace", tok) ? State::kCreateOrReplace
                                                     : State::kPassthrough;
        break;
      case State::kCreateOrReplace:
        state = TokenIsCustomKeyword("perfetto", tok)
                    ? State::kCreateOrReplacePerfetto
                    : State::kPassthrough;
        break;
      case State::kCreateOrReplacePerfetto:
      case State::kCreatePerfetto:
        if (TokenIsCustomKeyword("function", tok)) {
          return ParseCreatePerfettoFunction(state ==
                                             State::kCreateOrReplacePerfetto);
        }
        if (TokenIsSqliteKeyword("table", tok)) {
          return ParseCreatePerfettoTable();
        }
        if (TokenIsCustomKeyword("macro", tok)) {
          return ParseCreatePerfettoMacro(state ==
                                          State::kCreateOrReplacePerfetto);
        }
        base::StackString<1024> err(
            "Expected 'FUNCTION', 'TABLE' or 'MACRO' after 'CREATE PERFETTO', "
            "received '%*s'.",
            static_cast<int>(tok.str.size()), tok.str.data());
        return ErrorAtToken(tok, err.c_str());
    }
  }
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
  output_statement_ =
      CreateTable{std::move(name), tokenizer_.Substr(first, tok)};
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
  output_statement_ =
      CreateFunction{replace, std::move(prototype), std::move(ret),
                     tokenizer_.Substr(first, tok), table_return};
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
  output_statement_ =
      CreateMacro{replace, tokenizer_.SubstrToken(name), std::move(args),
                  tokenizer_.Substr(first, tok)};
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
  std::string traceback = tokenizer_.AsTraceback(token);
  status_ = base::ErrStatus("%s%s", traceback.c_str(), error);
  return false;
}

}  // namespace trace_processor
}  // namespace perfetto
