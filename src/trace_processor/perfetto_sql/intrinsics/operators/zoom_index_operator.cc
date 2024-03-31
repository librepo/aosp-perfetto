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

#include "src/trace_processor/perfetto_sql/intrinsics/operators/zoom_index_operator.h"

#include <sqlite3.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <utility>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/containers/implicit_inorder_forest.h"
#include "src/trace_processor/sqlite/bindings/sqlite_result.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto::trace_processor {
namespace {

constexpr char kSchema[] = R"(
  CREATE TABLE x(
    in_window_start BIGINT HIDDEN,
    in_window_end BIGINT HIDDEN,
    in_window_step BIGINT HIDDEN,
    id BIGINT,
    ts BIGINT,
    dur BIGINT,
    depth INTEGER,
    PRIMARY KEY(id)
  ) WITHOUT ROWID
)";

enum ColumnIndex : size_t {
  kInWindowStart = 0,
  kInWindowEnd,
  kInWindowStep,
  kId,
  kTs,
  kDur,
  kDepth,
};

constexpr std::initializer_list<size_t> kArgs = {
    kInWindowStart,
    kInWindowEnd,
    kInWindowStep,
};

using Iterable =
    ImplicitInorderForest<ZoomIndexOperatorModule::MaxDurAgg>::Iterable;

PERFETTO_ALWAYS_INLINE std::optional<ZoomIndexOperatorModule::MaxDurAgg::Value>
Find(ImplicitInorderForest<ZoomIndexOperatorModule::MaxDurAgg>& index,
     int64_t start_ts,
     int64_t end_ts,
     const Iterable* b,
     const Iterable* e) {
  const auto* start_ptr = std::lower_bound(
      b, e, start_ts, [](const Iterable& a, int64_t b) { return a.v.ts < b; });
  const auto* end_ptr =
      std::lower_bound(start_ptr, e, end_ts,
                       [](const Iterable& a, int64_t b) { return a.v.ts < b; });

  // TODO: describe special case.
  if (start_ptr == end_ptr && start_ptr > b) {
    const auto& before_start = (start_ptr - 1)->v;
    if (start_ts < before_start.ts + before_start.dur) {
      return before_start;
    }
  }
  auto start_idx = static_cast<size_t>(std::distance(b, start_ptr));
  auto end_idx = static_cast<size_t>(std::distance(b, end_ptr));
  return index.Query(start_idx, end_idx);
}

}  // namespace

int ZoomIndexOperatorModule::Create(sqlite3* db,
                                    void* raw_ctx,
                                    int argc,
                                    const char* const* argv,
                                    sqlite3_vtab** vtab,
                                    char**) {
  PERFETTO_CHECK(argc == 3);
  if (int ret = sqlite3_declare_vtab(db, kSchema); ret != SQLITE_OK) {
    return ret;
  }
  auto* ctx = GetContext(raw_ctx);
  auto it_and_inserted = ctx->state_by_name.Insert(argv[2], nullptr);
  PERFETTO_CHECK(
      it_and_inserted.second ||
      (it_and_inserted.first && it_and_inserted.first->get()->disconnected));

  auto state = std::make_unique<State>();
  *it_and_inserted.first = std::move(state);

  std::unique_ptr<Vtab> res = std::make_unique<Vtab>();
  res->context = ctx;
  res->name = argv[2];
  res->state = it_and_inserted.first->get();
  *vtab = res.release();
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Destroy(sqlite3_vtab* vtab) {
  auto* tab = GetVtab(vtab);
  PERFETTO_CHECK(tab->context->state_by_name.Erase(tab->name));
  delete tab;
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Connect(sqlite3* db,
                                     void* raw_ctx,
                                     int argc,
                                     const char* const* argv,
                                     sqlite3_vtab** vtab,
                                     char**) {
  PERFETTO_CHECK(argc == 3);
  if (int ret = sqlite3_declare_vtab(db, kSchema); ret != SQLITE_OK) {
    return ret;
  }
  auto* ctx = GetContext(raw_ctx);
  auto* ptr = ctx->state_by_name.Find(argv[2]);
  PERFETTO_CHECK(ptr);
  ptr->get()->disconnected = false;

  std::unique_ptr<Vtab> res = std::make_unique<Vtab>();
  res->context = ctx;
  res->name = argv[2];
  res->state = ptr->get();
  *vtab = res.release();
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Disconnect(sqlite3_vtab* vtab) {
  auto* tab = GetVtab(vtab);
  auto* ptr = tab->context->state_by_name.Find(tab->name);
  PERFETTO_CHECK(ptr);
  ptr->get()->disconnected = true;
  delete tab;
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::BestIndex(sqlite3_vtab*,
                                       sqlite3_index_info* info) {
  if (!sqlite::utils::BestIndexForFunctionArguments(info, kArgs)) {
    return SQLITE_CONSTRAINT;
  }
  if (info->nConstraint != kArgs.size()) {
    return SQLITE_CONSTRAINT;
  }
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Open(sqlite3_vtab*, sqlite3_vtab_cursor** cursor) {
  std::unique_ptr<Cursor> c = std::make_unique<Cursor>();
  *cursor = c.release();
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Close(sqlite3_vtab_cursor* cursor) {
  delete GetCursor(cursor);
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Filter(sqlite3_vtab_cursor* cursor,
                                    int,
                                    const char*,
                                    int argc,
                                    sqlite3_value** argv) {
  auto* t = GetVtab(cursor->pVtab);
  auto* c = GetCursor(cursor);
  if (PERFETTO_UNLIKELY(argc != kArgs.size())) {
    return sqlite::utils::SetError(t, "zoom_index: Wrong number of arguments");
  }

  c->values.clear();
  c->index = 0;

  int64_t start = sqlite3_value_int64(argv[0]);
  int64_t end = sqlite3_value_int64(argv[1]);
  int64_t step = sqlite3_value_int64(argv[2]);

  for (auto& index : t->state->forest) {
    const auto* b = index.begin();
    const auto* e = index.end();
    for (int64_t i = start; i < end; i += step) {
      auto it = Find(index, i, i + step, b, e);
      if (it && (c->values.empty() || c->values.back().id != it->id)) {
        int64_t old_ts = it->ts;
        it->ts = std::min(old_ts, i);
        it->dur = std::max(old_ts + it->dur, i + step) - it->ts;
        c->values.push_back(*it);
      }
    }
  }
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Next(sqlite3_vtab_cursor* cursor) {
  auto* c = GetCursor(cursor);
  c->index++;
  return SQLITE_OK;
}

int ZoomIndexOperatorModule::Eof(sqlite3_vtab_cursor* cursor) {
  auto* c = GetCursor(cursor);
  return c->index >= c->values.size();
}

int ZoomIndexOperatorModule::Column(sqlite3_vtab_cursor* cursor,
                                    sqlite3_context* ctx,
                                    int N) {
  auto* t = GetVtab(cursor->pVtab);
  auto* c = GetCursor(cursor);
  switch (N) {
    case ColumnIndex::kId:
      sqlite::result::Long(ctx, c->values[c->index].id);
      return SQLITE_OK;
    case ColumnIndex::kTs:
      sqlite::result::Long(ctx, c->values[c->index].ts);
      return SQLITE_OK;
    case ColumnIndex::kDur:
      sqlite::result::Long(ctx, c->values[c->index].dur);
      return SQLITE_OK;
    case ColumnIndex::kDepth:
      sqlite::result::Long(ctx, c->values[c->index].depth);
      return SQLITE_OK;
    default:
      return sqlite::utils::SetError(t, "Bad column");
  }
  PERFETTO_FATAL("For GCC");
}

int ZoomIndexOperatorModule::Rowid(sqlite3_vtab_cursor*, sqlite_int64*) {
  return SQLITE_ERROR;
}

int ZoomIndexOperatorModule::Update(sqlite3_vtab* tab,
                                    int,
                                    sqlite3_value** argv,
                                    sqlite_int64*) {
  auto* t = GetVtab(tab);

  // We only support inserts. Disallow deletes and updates.
  if (sqlite3_value_type(argv[0]) != SQLITE_NULL) {
    return sqlite::utils::SetError(tab, "Invalid number/value of arguments");
  }

  static constexpr uint32_t kOffset = 2;
  auto id = static_cast<uint32_t>(sqlite3_value_int64(argv[kOffset + kId]));
  int64_t ts = sqlite3_value_int64(argv[kOffset + kTs]);
  int64_t dur = sqlite3_value_int64(argv[kOffset + kDur]);
  auto depth =
      static_cast<uint32_t>(sqlite3_value_int64(argv[kOffset + kDepth]));
  if (PERFETTO_UNLIKELY(depth >= t->state->forest.size())) {
    t->state->forest.resize(depth + 1);
  }
  t->state->forest[depth].Push(MaxDurAgg::Value{id, depth, ts, dur});
  return SQLITE_OK;
}

}  // namespace perfetto::trace_processor
