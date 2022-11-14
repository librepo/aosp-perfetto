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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_SQLITE_REGISTRATION_TRACKER_H_
#define SRC_TRACE_PROCESSOR_SQLITE_SQLITE_REGISTRATION_TRACKER_H_

#include "perfetto/ext/base/flat_hash_map.h"

#include "src/trace_processor/db/table.h"
#include "src/trace_processor/dynamic/dynamic_table_generator.h"

namespace perfetto {
namespace trace_processor {

// Keeps track of objects (e.g. tables) which have been registered with SQLite
// to allow later querying of them.
class SqliteRegistrationTracker {
 public:
  struct TableLike {
    const Table* static_table;
  };

  // Should be called when a static table has been registed with SQLite.
  base::Status OnStaticTableRegistered(const Table& table);

 private:
  base::FlatHashMap<std::string, TableLike> table_like_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_SQLITE_REGISTRATION_TRACKER_H_
