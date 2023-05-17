// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "src/trace_processor/prelude/functions/math.h"
#include <cmath>

#include "perfetto/base/logging.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto::trace_processor {

namespace {

void ln(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  PERFETTO_CHECK(argc == 1);
  switch (sqlite3_value_numeric_type(argv[0])) {
    case SQLITE_INTEGER:
    case SQLITE_FLOAT:
      break;
    case SqlValue::kNull:
    case SqlValue::kString:
    case SqlValue::kBytes:
      return;
  }
  double value = sqlite3_value_double(argv[0]);
  if (value <= 0.0) {
    return;
  }
  sqlite3_result_double(ctx, std::log(value));
}

void exp(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  PERFETTO_CHECK(argc == 1);
  switch (sqlite3_value_numeric_type(argv[0])) {
    case SQLITE_INTEGER:
    case SQLITE_FLOAT:
      break;
    case SqlValue::kNull:
    case SqlValue::kString:
    case SqlValue::kBytes:
      return;
  }
  sqlite3_result_double(ctx, std::exp(sqlite3_value_double(argv[0])));
}

base::Status RegisterFunction(sqlite3* db,
                              const char* name,
                              void (*func)(sqlite3_context*,
                                           int,
                                           sqlite3_value**)) {
  int flags = SQLITE_UTF8 | SQLITE_DETERMINISTIC;
  int ret = sqlite3_create_function_v2(db, name, 1, flags, nullptr, func,
                                       nullptr, nullptr, nullptr);
  if (ret != SQLITE_OK) {
    return base::ErrStatus("Unable to register function with name %s", name);
  }
  return base::OkStatus();
}

}  // namespace

base::Status MathFunctions::Register(sqlite3* db) {
  base::Status status = RegisterFunction(db, "ln", ln);
  if (!status.ok()) {
    return status;
  }
  return RegisterFunction(db, "exp", exp);
}

}  // namespace perfetto::trace_processor
