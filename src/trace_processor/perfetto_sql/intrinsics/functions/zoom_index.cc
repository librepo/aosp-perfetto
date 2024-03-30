/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/perfetto_sql/intrinsics/functions/zoom_index.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/perfetto_sql/intrinsics/functions/tables_py.h"
#include "src/trace_processor/sqlite/bindings/sqlite_aggregate_function.h"
#include "src/trace_processor/sqlite/bindings/sqlite_result.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"

namespace perfetto::trace_processor {
namespace tables {
ZoomIndexTable::~ZoomIndexTable() = default;
}  // namespace tables
namespace {

struct MaxDurAgg {
  struct Value {
    uint32_t id;
    int64_t ts;
    int64_t dur;
  };

  static Value Create(uint32_t id, int64_t ts, int64_t dur) {
    return Value{id, ts, dur};
  }

  static Value Combine(const Value& a, const Value& b) {
    return a.dur < b.dur ? b : a;
  }

  static Value Combine(const std::optional<Value>& a, const Value& b) {
    return !a || a->dur < b.dur ? b : *a;
  }
};

template <typename Aggregate>
class ImplicitInorderForest {
 public:
  using Value = typename Aggregate::Value;
  using BinarySearchValue = std::array<Value, 2>;

  void Push(uint32_t id, int64_t ts, int64_t dur) {
    values_.push_back(Aggregate::Create(id, ts, dur));

    size_t len = values_.size();
    auto levels_to_index = static_cast<uint32_t>(__builtin_ctzl(~len)) - 1;

    size_t cur = len - 1;
    for (uint32_t level = 0; level < levels_to_index; ++level) {
      size_t prev_higher_level = cur - (1 << level);
      values_[prev_higher_level] =
          Aggregate::Combine(values_[prev_higher_level], values_[cur]);
      cur = prev_higher_level;
    }
    values_.push_back(values_[len - (1 << levels_to_index)]);
  }

  std::optional<Value> Query(int64_t start_ts, int64_t end_ts) const {
    auto* begin = reinterpret_cast<const BinarySearchValue*>(values_.data());
    auto* end = reinterpret_cast<const BinarySearchValue*>(values_.data() +
                                                           values_.size());
    auto* start_ptr = std::upper_bound(
        begin, end, start_ts, [](int64_t a, const BinarySearchValue& b) {
          return a < b[0].ts + b[0].dur;
        });
    auto* end_ptr = std::lower_bound(
        start_ptr, end, end_ts,
        [](const BinarySearchValue& a, int64_t b) { return a[0].ts < b; });

    size_t start_idx = static_cast<size_t>(std::distance(begin, start_ptr)) * 2;
    size_t end_idx = static_cast<size_t>(std::distance(begin, end_ptr)) * 2;

    auto left_child_at = [](size_t node, size_t level) {
      // every even power of two block at each level is on the left
      return ((node >> level) & 1) == 0;
    };
    auto skip = [](size_t level) {
      // lvl 0 skips self and agg node next to it, steps up by powers of 2
      return 2ul << level;
    };
    auto agg_node = [](size_t node, size_t level) {
      // lvl 0 is us+0, lvl 1 is us+1, steps by power of 2
      return node + (1 << level) - 1;
    };

    std::optional<Value> combined{};
    while (start_idx < end_idx) {
      uint32_t up_level = 1;
      while (left_child_at(start_idx, up_level) &&
             start_idx + skip(up_level) <= end_idx) {
        up_level += 1;
      }
      uint32_t level = up_level - 1;
      combined =
          Aggregate::Combine(combined, values_[agg_node(start_idx, level)]);
      start_idx += skip(level);
    }
    return combined;
  }

 private:
  std::vector<Value> values_;
};

struct AggCtx : SqliteAggregateContext<AggCtx> {
  std::unique_ptr<ImplicitInorderForest<MaxDurAgg>> forest;
};

}  // namespace

void ZoomIndexBuilder::Step(sqlite3_context* ctx,
                            int argc,
                            sqlite3_value** argv) {
  if (argc != kArgCount) {
    return sqlite::utils::SetError(
        ctx, base::Status("zoom_index: invalid numnber of arguments"));
  }

  auto id = static_cast<uint32_t>(sqlite3_value_int64(argv[0]));
  int64_t ts = sqlite3_value_int64(argv[1]);
  int64_t dur = sqlite3_value_int64(argv[2]);

  auto& c = AggCtx::GetOrCreateContextForStep(ctx);
  if (auto& forest = c.forest; PERFETTO_UNLIKELY(!forest)) {
    forest = std::make_unique<ImplicitInorderForest<MaxDurAgg>>();
  }
  c.forest->Push(id, ts, dur);
}

void ZoomIndexBuilder::Final(sqlite3_context* ctx) {
  auto scoped = AggCtx::GetContextOrNullForFinal(ctx);
  if (!*scoped) {
    return sqlite::result::Null(ctx);
  }
  return sqlite::result::RawPointer(
      ctx, scoped.get()->forest.release(), "ImplicitInorderForest",
      [](void* ptr) {
        delete static_cast<ImplicitInorderForest<MaxDurAgg>*>(ptr);
      });
}

void ZoomIndexQuery::Step(sqlite3_context* ctx, int, sqlite3_value** argv) {
  auto* index = static_cast<ImplicitInorderForest<MaxDurAgg>*>(
      sqlite3_value_pointer(argv[0], "ImplicitInorderForest"));
  int64_t start = sqlite3_value_int64(argv[1]);
  int64_t end = sqlite3_value_int64(argv[2]);
  int64_t step = sqlite3_value_int64(argv[3]);

  auto table = std::make_unique<tables::ZoomIndexTable>(GetUserData(ctx));
  std::optional<uint32_t> prev_id;
  for (int64_t i = start; i < end; i += step) {
    if (auto it = index->Query(i, i + step); it && it->id != prev_id) {
      table->Insert(it->id);
      prev_id = it->id;
    }
  }
  return sqlite::result::RawPointer(
      ctx, table.release(), "TABLE",
      [](void* ptr) { delete static_cast<tables::ZoomIndexTable*>(ptr); });
}

}  // namespace perfetto::trace_processor
