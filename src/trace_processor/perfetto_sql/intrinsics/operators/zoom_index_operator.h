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

#ifndef SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_OPERATORS_ZOOM_INDEX_OPERATOR_H_
#define SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_OPERATORS_ZOOM_INDEX_OPERATOR_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "perfetto/ext/base/flat_hash_map.h"
#include "src/trace_processor/containers/implicit_inorder_forest.h"
#include "src/trace_processor/sqlite/bindings/sqlite_module.h"

namespace perfetto::trace_processor {

class TraceStorage;

// Operator table which can emit spans of a configurable duration.
struct ZoomIndexOperatorModule : sqlite::Module<ZoomIndexOperatorModule> {
  struct MaxDurAgg {
    struct Value {
      uint32_t id;
      uint32_t depth;
      int64_t ts;
      int64_t dur;
    };
    static Value Combine(const Value& a, const Value& b) {
      return a.dur < b.dur ? b : a;
    }
    static Value Combine(const std::optional<Value>& a, const Value& b) {
      return !a || a->dur < b.dur ? b : *a;
    }
  };
  struct State {
    std::vector<ImplicitInorderForest<MaxDurAgg>> forest;
    bool disconnected = false;
  };
  struct Context {
    base::FlatHashMap<std::string, std::unique_ptr<State>> state_by_name;
  };
  struct Vtab : sqlite::Module<ZoomIndexOperatorModule>::Vtab {
    Context* context;
    std::string name;
    State* state = nullptr;
  };
  struct Cursor : sqlite::Module<ZoomIndexOperatorModule>::Cursor {
    std::vector<MaxDurAgg::Value> values;
    uint32_t index = 0;
  };

  static constexpr auto kType = kCreateOnly;
  static constexpr bool kDoesOverloadFunctions = false;

  static int Create(sqlite3*,
                    void*,
                    int,
                    const char* const*,
                    sqlite3_vtab**,
                    char**);
  static int Destroy(sqlite3_vtab*);

  static int Connect(sqlite3*,
                     void*,
                     int,
                     const char* const*,
                     sqlite3_vtab**,
                     char**);
  static int Disconnect(sqlite3_vtab*);

  static int BestIndex(sqlite3_vtab*, sqlite3_index_info*);

  static int Open(sqlite3_vtab*, sqlite3_vtab_cursor**);
  static int Close(sqlite3_vtab_cursor*);

  static int Filter(sqlite3_vtab_cursor*,
                    int,
                    const char*,
                    int,
                    sqlite3_value**);
  static int Next(sqlite3_vtab_cursor*);
  static int Eof(sqlite3_vtab_cursor*);
  static int Column(sqlite3_vtab_cursor*, sqlite3_context*, int);
  static int Rowid(sqlite3_vtab_cursor*, sqlite_int64*);

  static int Update(sqlite3_vtab*, int, sqlite3_value**, sqlite_int64*);
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_PERFETTO_SQL_INTRINSICS_OPERATORS_ZOOM_INDEX_OPERATOR_H_
