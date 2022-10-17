/*
 * Copyright (C) 2021 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_EXTEND_TABLE_H_
#define SRC_TRACE_PROCESSOR_SQLITE_EXTEND_TABLE_H_

#include <sqlite3.h>
#include <unordered_map>

#include "perfetto/trace_processor/trace_processor.h"
#include "src/trace_processor/sqlite/db_sqlite_table.h"

namespace perfetto {
namespace trace_processor {

class ExtendTable : public DbSqliteTable {
 public:
  struct Context {
    TraceProcessor* trace_processor;
    const base::FlatHashMap<std::string, const Table*>* map;
  };

  ExtendTable(std::string table_name,
              Schema schema,
              DbSqliteTable::Context context);
  ~ExtendTable() override;

  // Table implementation.
  static base::Status Create(sqlite3* db,
                             std::string name,
                             Context context,
                             int argc,
                             const char* const* argv,
                             std::unique_ptr<ExtendTable>&);

  static void RegisterTable(
      sqlite3* db,
      TraceProcessor* trace_processor,
      const base::FlatHashMap<std::string, const Table*>& table_map) {
    Context context{trace_processor, &table_map};
    SqliteTable::Register<ExtendTable>(db, context, "extend_table", false,
                                       true);
  }
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_EXTEND_TABLE_H_
