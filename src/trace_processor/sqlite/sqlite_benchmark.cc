// Copyright (C) 2020 The Android Open Source Project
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

#include <array>
#include <random>

#include <benchmark/benchmark.h>
#include <sqlite3.h>

#include "src/trace_processor/sqlite/scoped_db.h"

namespace {

using perfetto::trace_processor::ScopedDb;
using perfetto::trace_processor::ScopedStmt;

class BenchmarkCursor : public sqlite3_vtab_cursor {
 public:
  BenchmarkCursor() : rnd_engine_(kRandomSeed) {}

  int Next() {
    if (idx_++ % column_buffer_.size() == 0) {
      for (uint32_t i = 0; i < column_buffer_.size(); ++i) {
        column_buffer_[i] = static_cast<int64_t>(rnd_engine_());
      }
    }
    return SQLITE_OK;
  }

  int Eof() { return false; }

  int Column(sqlite3_context* ctx, int) {
    sqlite3_result_int64(ctx, column_buffer_[idx_ % column_buffer_.size()]);
    return SQLITE_OK;
  }

 private:
  static constexpr uint32_t kRandomSeed = 476;

  uint32_t idx_ = 0;
  std::array<int64_t, 1024> column_buffer_;

  std::minstd_rand0 rnd_engine_;
};

static void BM_SqliteStepAndResult(benchmark::State& state) {
  sqlite3_initialize();

  ScopedDb db;
  {
    sqlite3* raw_db = nullptr;
    PERFETTO_CHECK(sqlite3_open(":memory:", &raw_db) == SQLITE_OK);
    db.reset(raw_db);
  }

  sqlite3_module module;
  memset(&module, 0, sizeof(module));

  auto create_fn = [](sqlite3* xdb, void*, int, const char* const*,
                      sqlite3_vtab** tab, char**) {
    int res =
        sqlite3_declare_vtab(xdb, "CREATE TABLE x(id BIG INT PRIMARY KEY);");
    if (res != SQLITE_OK)
      return res;
    *tab = new sqlite3_vtab();
    return SQLITE_OK;
  };
  auto destroy_fn = [](sqlite3_vtab* t) {
    delete static_cast<sqlite3_vtab*>(t);
    return SQLITE_OK;
  };
  module.xCreate = create_fn;
  module.xConnect = create_fn;
  module.xDisconnect = destroy_fn;
  module.xDestroy = destroy_fn;
  module.xOpen = [](sqlite3_vtab*, sqlite3_vtab_cursor** c) {
    *c = new BenchmarkCursor();
    return SQLITE_OK;
  };
  module.xBestIndex = [](sqlite3_vtab*, sqlite3_index_info* idx) {
    idx->orderByConsumed = true;
    for (int i = 0; i < idx->nConstraint; ++i) {
      idx->aConstraintUsage[i].omit = true;
    }
    return SQLITE_OK;
  };
  module.xClose = [](sqlite3_vtab_cursor* c) {
    delete static_cast<BenchmarkCursor*>(c);
    return SQLITE_OK;
  };
  module.xFilter = [](sqlite3_vtab_cursor*, int, const char*, int,
                      sqlite3_value**) { return SQLITE_OK; };
  module.xNext = [](sqlite3_vtab_cursor* c) {
    return static_cast<BenchmarkCursor*>(c)->Next();
  };
  module.xEof = [](sqlite3_vtab_cursor* c) {
    return static_cast<BenchmarkCursor*>(c)->Eof();
  };
  module.xColumn = [](sqlite3_vtab_cursor* c, sqlite3_context* a, int b) {
    return static_cast<BenchmarkCursor*>(c)->Column(a, b);
  };
  int res =
      sqlite3_create_module_v2(*db, "benchmark", &module, nullptr, nullptr);
  PERFETTO_CHECK(res == SQLITE_OK);

  ScopedStmt stmt;
  {
    sqlite3_stmt* raw_stmt;
    std::string sql = "SELECT id from benchmark";
    int err = sqlite3_prepare_v2(*db, sql.c_str(), static_cast<int>(sql.size()),
                                 &raw_stmt, nullptr);
    PERFETTO_CHECK(err == SQLITE_OK);
    stmt.reset(raw_stmt);
  }

  for (auto _ : state) {
    benchmark::DoNotOptimize(sqlite3_step(*stmt));
    benchmark::DoNotOptimize(sqlite3_column_int64(*stmt, 0));
  }
}
BENCHMARK(BM_SqliteStepAndResult);

}  // namespace
