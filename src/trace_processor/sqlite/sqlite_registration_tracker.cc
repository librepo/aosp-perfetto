/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "src/trace_processor/sqlite/sqlite_registration_tracker.h"

#include <sqlite3.h>

namespace perfetto {
namespace trace_processor {

void SqliteRegistrationTracker::OnStaticTableRegistered(std::string name,
                                                        const Table& table) {
  table_like_.Insert(std::move(name), TableLike::StaticTable(table));
}

void SqliteRegistrationTracker::OnSqlColumnarTableRegistered(
    std::string name,
    const Table& table) {
  table_like_.Insert(std::move(name), TableLike::SqlColumnarTable(table));
}

SqliteRegistrationTracker::TableLike::TableLike(Type type,
                                                const Table* static_table,
                                                const Table* sql_columnar_table)
    : type_(type),
      static_table_(static_table),
      sql_columnar_table_(sql_columnar_table) {}

}  // namespace trace_processor
}  // namespace perfetto
