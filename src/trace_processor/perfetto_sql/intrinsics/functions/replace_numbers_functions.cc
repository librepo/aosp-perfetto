/*
 * Copyright (C) 2025 The Android Open Source Project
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

#include "src/trace_processor/perfetto_sql/intrinsics/functions/replace_numbers_functions.h"

#include <stdlib.h>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <deque>
#include <iterator>
#include <optional>
#include <type_traits>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/status.h"
#include "protos/perfetto/trace_processor/stack.pbzero.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/functions/sql_function.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

//  REPLACE_HEX_DECIMALS(name STRING)
//  Replaces all hex decimals that appear in string provided it is prefixed by
//  a string in prefix list
struct ReplaceHexDecimalsFunction : public SqlFunction {
  static constexpr char kFunctionName[] = "REPLACE_HEX_DECIMALS";

  using Context = void;

  static base::Status Run(void* cxt,
                          size_t argc,
                          sqlite3_value** argv,
                          SqlValue& out,
                          Destructors& destructors) {
    base::Status status = RunImpl(cxt, argc, argv, out, destructors);
    if (!status.ok()) {
      return base::ErrStatus("%s: %s", kFunctionName, status.message().c_str());
    }
    return status;
  }

  static base::Status RunImpl(void*,
                              size_t argc,
                              sqlite3_value** argv,
                              SqlValue& out,
                              Destructors&) {
    if (argc != 1) {
      return base::ErrStatus(
          "%s; Invalid number of arguments: expected 1, actual %zu",
          kFunctionName, argc);
    }
    std::optional<std::string> value = sqlite::utils::SqlValueToString(
        sqlite::utils::SqliteValueToSqlValue(argv[0]));
    if (!value.has_value()) {
      return base::ErrStatus("Invalid argument for %s expected string",
                             kFunctionName);
    }
    std::string input = value.value();

    const std::vector<std::string> kPrefixes = {"0x", "@", "=", "0X"};
    std::string result;
    size_t i = 0;

    while (i < input.length()) {
      bool prefix_found = false;
      size_t prefix_len = 0;

      for (const auto& prefix : kPrefixes) {
        if (i + prefix.length() <= input.length() &&
            input.substr(i, prefix.length()) == prefix) {
          prefix_found = true;
          prefix_len = prefix.length();
          break;
        }
      }

      if (prefix_found) {
        size_t start = i;
        result += input.substr(start, prefix_len);
        i += prefix_len;
        if (i < input.length() && isxdigit(input[i])) {
          while (i < input.length() && isxdigit(input[i])) {
            i++;
          }
          result += "<hex>";
        }
      } else {
        result += input[i];
        i++;
      }
    }
    char* result_cstr = new char[result.length() + 1];
    strcpy(result_cstr, result.c_str());
    out = SqlValue::String(result_cstr);
    return base::OkStatus();
  }
};

}  // namespace

base::Status RegisterReplaceNumbersFunctions(PerfettoSqlEngine* engine,
                                             TraceProcessorContext* context) {
  return engine->RegisterStaticFunction<ReplaceHexDecimalsFunction>(
      ReplaceHexDecimalsFunction::kFunctionName, 1, context->storage.get());
}

}  // namespace trace_processor
}  // namespace perfetto
