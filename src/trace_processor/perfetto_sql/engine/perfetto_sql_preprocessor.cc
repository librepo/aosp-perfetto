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
#include <unordered_set>

#include "perfetto/base/status.h"
#include "src/trace_processor/sqlite/sql_source.h"
#include "src/trace_processor/sqlite/sqlite_tokenizer.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {

PerfettoSqlPreprocessor::PerfettoSqlPreprocessor(SqlSource source)
    : global_tokenizer_(std::move(source)) {}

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
  SqliteTokenizer::Token tok = global_tokenizer_.NextNonWhitespace();
  while (tok.token_type == SqliteTokenType::TK_SEMI) {
    tok = global_tokenizer_.NextNonWhitespace();
  }

  // If we see a terminal statement even at this point, we must have hit EOF so
  // just return false.
  if (tok.IsTerminal()) {
    PERFETTO_CHECK(tok.token_type != SqliteTokenType::TK_SEMI);
    return false;
  }

  SqlSource stmt =
      global_tokenizer_.Substr(tok, global_tokenizer_.NextTerminal());
  auto stmt_or = RewriteInternal(stmt, {});
  if (stmt_or.ok()) {
    statement_ = std::move(*stmt_or);
    return true;
  }
  status_ = stmt_or.status();
  return false;
}

base::StatusOr<SqlSource> PerfettoSqlPreprocessor::RewriteInternal(
    const SqlSource& source,
    const std::unordered_map<std::string, SqlSource>& outer_args) {
  SqlSource::Rewriter rewriter(source);
  SqliteTokenizer tokenizer(source);
  for (SqliteTokenizer::Token tok = tokenizer.NextNonWhitespace(), prev;;
       prev = tok, tok = tokenizer.NextNonWhitespace()) {
    if (tok.IsTerminal()) {
      break;
    }
    if (tok.token_type == SqliteTokenType::TK_VARIABLE &&
        !seen_macros_.empty()) {
      PERFETTO_CHECK(tok.str.size() >= 2);
      if (tok.str[0] != '$') {
        return ErrorAtToken(tokenizer, tok, "Variables must start with $");
      }
      auto arg_it = outer_args.find(std::string(tok.str.substr(1)));
      if (arg_it == outer_args.end()) {
        return ErrorAtToken(tokenizer, tok, "Variable not found");
      }
      tokenizer.RewriteToken(rewriter, tok, arg_it->second);
      continue;
    }
    if (tok.token_type != SqliteTokenType::TK_ILLEGAL || tok.str != "!") {
      continue;
    }
    if (prev.token_type == SqliteTokenType::TK_VARIABLE) {
      // TODO(290185551): add a link to macro documentation.
      return ErrorAtToken(tokenizer, prev,
                          "Macro name cannot contain a variable");
    }
    if (prev.token_type != SqliteTokenType::TK_ID) {
      // TODO(290185551): add a link to macro documentation.
      return ErrorAtToken(tokenizer, prev, "Macro invocation is invalid");
    }

    // Get the opening left parenthesis.
    tok = tokenizer.NextNonWhitespace();
    if (tok.token_type != SqliteTokenType::TK_LP) {
      // TODO(290185551): add a link to macro documentation.
      return ErrorAtToken(tokenizer, tok,
                          "( expected to open macro invocation");
    }

    std::string macro_name(prev.str);
    Macro* macro = macros_.Find(macro_name);
    if (!macro) {
      // TODO(290185551): add a link to macro documentation.
      return ErrorAtToken(tokenizer, prev, "Macro does not exist");
    }

    if (seen_macros_.count(macro_name)) {
      // TODO(290185551): add a link to macro documentation.
      return ErrorAtToken(tokenizer, prev,
                          "Macros cannot be recursive or mutually recursive");
    }

    // Get the macro args.
    std::unordered_map<std::string, SqlSource> inner_args;
    std::optional<SqliteTokenizer::Token> arg_start;
    auto add_arg = [this, &arg_start, &inner_args, &outer_args, &tokenizer](
                       Macro* macro, const SqliteTokenizer::Token& tok) {
      if (macro->args.size() <= inner_args.size()) {
        // TODO(lalitm): add a link to macro documentation.
        return ErrorAtToken(tokenizer, tok, "Macro invoked with too many args");
      }

      base::StatusOr<SqlSource> res =
          RewriteInternal(tokenizer.Substr(*arg_start, tok), outer_args);
      RETURN_IF_ERROR(res.status());
      inner_args.emplace(macro->args[inner_args.size()], *res);
      arg_start = std::nullopt;
      return base::OkStatus();
    };
    uint32_t nested_parens = 0;
    for (tok = tokenizer.NextNonWhitespace();;
         tok = tokenizer.NextNonWhitespace()) {
      if (tok.IsTerminal()) {
        if (tok.token_type == SqliteTokenType::TK_SEMI) {
          // TODO(290185551): add a link to macro documentation.
          return ErrorAtToken(tokenizer, tok,
                              "Semi-colon is not allowed in macro invocation");
        }
        // TODO(290185551): add a link to macro documentation.
        return ErrorAtToken(tokenizer, tok, "Macro invocation not complete");
      }

      if (tok.token_type == SqliteTokenType::TK_RP) {
        if (nested_parens-- == 0) {
          if (arg_start) {
            RETURN_IF_ERROR(add_arg(macro, tok));
          }
          break;
        }
        continue;
      }

      if (nested_parens == 0 && tok.token_type == SqliteTokenType::TK_COMMA) {
        if (!arg_start) {
          // TODO(290185551): add a link to macro documentation.
          return ErrorAtToken(tokenizer, tok, "Macro arg is empty");
        }
        RETURN_IF_ERROR(add_arg(macro, tok));
        continue;
      }

      if (!arg_start) {
        arg_start = tok;
      }

      if (tok.token_type == SqliteTokenType::TK_LP) {
        nested_parens++;
        continue;
      }
    }

    if (inner_args.size() < macro->args.size()) {
      // TODO(lalitm): add a link to macro documentation.
      return ErrorAtToken(tokenizer, tok, "Macro invoked with too few args");
    }
    PERFETTO_CHECK(inner_args.size() == macro->args.size());

    seen_macros_.emplace(macro->name.sql());
    auto source_or = RewriteInternal(macro->sql, inner_args);
    RETURN_IF_ERROR(source_or.status());
    seen_macros_.erase(macro->name.sql());

    tokenizer.Rewrite(rewriter, prev, tok, std::move(*source_or),
                      SqliteTokenizer::EndToken::kInclusive);
  }
  return std::move(rewriter).Build();
}

base::Status PerfettoSqlPreprocessor::ErrorAtToken(
    const SqliteTokenizer& tokenizer,
    const SqliteTokenizer::Token& token,
    const char* error) {
  std::string traceback = tokenizer.AsTraceback(token);
  return base::ErrStatus("%s%s", traceback.c_str(), error);
}

}  // namespace trace_processor
}  // namespace perfetto
