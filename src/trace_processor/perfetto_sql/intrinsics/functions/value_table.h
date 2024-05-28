/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_VALUE_TABLE_H_
#define SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_VALUE_TABLE_H_

#include <sqlite3.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/runtime_table.h"
#include "src/trace_processor/sqlite/bindings/sqlite_aggregate_function.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto::trace_processor {

struct ValueTableAgg : public SqliteAggregateFunction<ValueTableAgg> {
  struct Context : SqliteAggregateContext<Context> {
    std::optional<RuntimeTable::Builder> builder;
    uint32_t rows = 0;
  };
  using UserDataContext = StringPool;

  static void Step(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
    auto& context = Context::GetOrCreateContextForStep(ctx);
    if (!context.builder) {
      std::vector<std::string> col_names(static_cast<size_t>(argc));
      for (uint32_t i = 0; i < col_names.size(); ++i) {
        col_names[i] = base::StackString<32>("col%u", i).ToStdString();
      }
      context.builder =
          RuntimeTable::Builder(GetUserData(ctx), std::move(col_names));
    }
    for (uint32_t i = 0; i < static_cast<uint32_t>(argc); ++i) {
      switch (sqlite3_value_type(argv[i])) {
        case SQLITE_NULL:
          if (auto s = context.builder->AddNull(i); !s.ok()) {
            return sqlite::utils::SetError(ctx, s);
          }
          break;
        case SQLITE_INTEGER: {
          int64_t value = sqlite3_value_int64(argv[i]);
          if (auto s = context.builder->AddInteger(i, value); !s.ok()) {
            return sqlite::utils::SetError(ctx, s);
          }
          break;
        }
        case SQLITE_FLOAT: {
          double value = sqlite3_value_double(argv[i]);
          if (auto s = context.builder->AddFloat(i, value); !s.ok()) {
            return sqlite::utils::SetError(ctx, s);
          }
          break;
        }
        case SQLITE_TEXT: {
          const char* v =
              reinterpret_cast<const char*>(sqlite3_value_text(argv[i]));
          if (auto s = context.builder->AddText(i, v); !s.ok()) {
            return sqlite::utils::SetError(ctx, s);
          }
          break;
        }
        case SQLITE_BLOB:
          return sqlite::utils::SetError(
              ctx, base::Status("Unsupported blob type in column"));
      }
    }
    context.rows++;
  }

  static void Final(sqlite3_context* ctx) {
    auto context = Context::GetContextOrNullForFinal(ctx);
    if (!context) {
      return;
    }
    auto table = std::move(*context.get()->builder).Build(context.get()->rows);
    if (!table.ok()) {
      return sqlite::utils::SetError(ctx, table.status());
    }
    sqlite3_result_blob(
        ctx, table->release(), sizeof(RuntimeTable),
        [](void* ptr) { delete static_cast<RuntimeTable*>(ptr); });
  }
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_FUNCTIONS_VALUE_TABLE_H_
