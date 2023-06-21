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

#include "src/trace_processor/prelude/functions/sqlite3_reverse.h"

#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto {
namespace trace_processor {

namespace {

void sqlite_reverse(sqlite3_context* context,
                      int argc,
                      sqlite3_value** argv) {
  PERFETTO_DCHECK(argc == 1);
  if (sqlite3_value_type(argv[0]) != SQLITE_TEXT) {
    sqlite3_result_null(context);
    return;
  }
  const char* in = reinterpret_cast<const char*>(sqlite3_value_text(argv[0]));
  char* result = strdup(in);
  // Reverse the string.
  int n = static_cast<int>(strlen(result));
  for (int i = 0; i < n / 2; i++) {
    char temp = result[i];
    result[i] = result[n - i - 1];
    result[n - i - 1] = temp;
  }
  sqlite3_result_text(context, result, n, sqlite_utils::kSqliteTransient);
}
}  // namespace

void sqlite3_reverse_init(sqlite3* db) {
  PERFETTO_CHECK(sqlite3_create_function(db, "reverse", 1,
                                         SQLITE_UTF8 | SQLITE_DETERMINISTIC,
                                         nullptr, &sqlite_reverse, nullptr,
                                         nullptr) == SQLITE_OK);
}

}  // namespace trace_processor
}  // namespace perfetto
