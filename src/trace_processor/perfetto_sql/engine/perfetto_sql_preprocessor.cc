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

#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_preprocessor.h"

#include "src/trace_processor/sqlite/sqlite_tokenizer.h"

namespace perfetto {
namespace trace_processor {
namespace {
using Token = SqliteTokenizer::Token;
}

bool PerfettoSqlPreprocessor::RegisterMacro(Macro macro) {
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

bool PerfettoSqlPreprocessor::NextStatement() {
  PERFETTO_CHECK(status_.ok());

  // Skip through any number of semi-colons (representing empty statements).
  Token tok;
  for (tok = tokenizer_.NextNonWhitespace();;
       tok = tokenizer_.NextNonWhitespace()) {
    if (!tok.IsTerminal()) {
      break;
    }
    if (tok.IsTerminal() && tok.token_type != SqliteTokenType::TK_SEMI) {
      return false;
    }
  }

  SqlSource stmt = tokenizer_.Substr(tok, tokenizer_.NextTerminal());
  SqlSource::Rewriter rewriter(stmt);
  Token prev;
  for (tok = tokenizer_.NextNonWhitespace();;
       tok = tokenizer_.NextNonWhitespace()) {
    if (tok.IsTerminal()) {
      break;
    }
    if (tok.token_type != SqliteTokenType::TK_ILLEGAL || tok.str != "!") {
      continue;
    }
    if (prev.token_type != SqliteTokenType::TK_ID) {
      // TODO(lalitm): add a link to macro documentation.
      return ErrorAtToken(prev, "Macro invocation is invalid");
    }

    // Get the opening LP.
    tok = tokenizer_.NextNonWhitespace();
    if (tok.token_type != SqliteTokenType::TK_LP) {
      return ErrorAtToken(tok, "( expected to open macro invocation");
    }

    // Get the macro args.
    std::vector<SqlSource> args;
    std::optional<Token> arg_start;
    uint32_t nested_parens = 0;
    for (tok = tokenizer_.NextNonWhitespace();;
         tok = tokenizer_.NextNonWhitespace()) {
      if (tok.IsTerminal()) {
        if (tok.token_type == SqliteTokenType::TK_SEMI) {
          return ErrorAtToken(prev,
                              "Semi-colon is not allowed in macro invocation");
        }
        return ErrorAtToken(prev, "Macro invocation not complete");
      }

      if (tok.token_type == SqliteTokenType::TK_LP) {
        nested_parens++;
        continue;
      }

      if (tok.token_type == SqliteTokenType::TK_RP) {
        if (nested_parens-- == 0) {
          if (arg_start) {
            return ErrorAtToken(tok, "Macro arg is empty");
          }
          break;
        }
        continue;
      }

      if (nested_parens == 0 && tok.token_type == SqliteTokenType::TK_COMMA) {
        if (!arg_start) {
          return ErrorAtToken(tok, "Macro arg is empty");
        }
        args.push_back(tokenizer_.Substr(*arg_start, tok));
        arg_start = std::nullopt;
      }
    }

    auto* macro = macros_.Find(std::string(prev.str));
    if (!macro) {
      return ErrorAtToken(prev, "Macro does not exist");
    }
    // macro->args
  }
  statement_ = std::move(rewriter).Build();
  return true;
}

bool PerfettoSqlPreprocessor::ErrorAtToken(const SqliteTokenizer::Token& token,
                                           const char* error) {
  std::string traceback = tokenizer_.AsTraceback(token);
  status_ = base::ErrStatus("%s%s", traceback.c_str(), error);
  return false;
}

}  // namespace trace_processor
}  // namespace perfetto
