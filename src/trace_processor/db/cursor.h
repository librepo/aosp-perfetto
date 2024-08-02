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

#ifndef SRC_TRACE_PROCESSOR_DB_CURSOR_H_
#define SRC_TRACE_PROCESSOR_DB_CURSOR_H_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column/storage_layer.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/db/table.h"

namespace perfetto::trace_processor {

class Cursor {
 public:
  struct Callback {
    void On(const char*);
    void On(double);
    void On(int32_t);
    void On(uint32_t);
    void On(int64_t);
    void OnNull();
  };

  template <typename C>
  static Cursor MakeCursor(const Table& table, Query query) {
    Cursor c(table, std::move(query));
    PERFETTO_CHECK(table.columns().size() < 64);
    c.column_states_.resize(
        table.columns().size(),
        ColumnState{{}, std::numeric_limits<uint32_t>::max(), nullptr, {}});

    for (uint32_t i = 0; i < table.columns().size(); ++i) {
      c.column_states_[i].ptr = table.storage_layers_[i]->GetStoragePtr();

      uint32_t overlay_index = table.columns_[i].overlay_index();
      c.column_states_[i].offset =
          (table.overlay_layers_[overlay_index] || table.null_layers_[i]) &&
                  c.query_.IsColumnUsed(i)
              ? c.raw_offset_count_++
              : std::numeric_limits<uint32_t>::max();

      size_t type_index = c.column_states_[i].ptr.index();
      c.column_states_[i].callback_options =
          table.null_layers_[i] ? GetCallback<C, true>(type_index)
                                : GetCallback<C, false>(type_index);
    }
    c.try_id_search_ = table.ShouldTryIdSearch(c.query_);
    return c;
  }

  // Reexecutes the query held by this cursor.
  PERFETTO_ALWAYS_INLINE void Filter() {
    bool is_range = false;
    if (PERFETTO_LIKELY(try_id_search_)) {
      is_range = table_->TryIdSearch(query_.constraints, row_, row_end_);
    }
    if (PERFETTO_LIKELY(is_range)) {
      offset_count_ = raw_offset_count_;
      indexes_.resize(row_end_ == row_ ? 0 : offset_count_);
      indexes_ptr_ = indexes_.data();
      std::fill(indexes_.begin(), indexes_.end(), row_);
    } else {
      RowMap rm = table_->QueryToRowMap(query_);
      is_range = rm.IsRange();
      if (PERFETTO_LIKELY(is_range)) {
        const Range* range = rm.GetIfRange();
        row_ = range->start;
        row_end_ = range->end;

        offset_count_ = raw_offset_count_;
        indexes_.resize(range->size() * offset_count_);
        indexes_ptr_ = indexes_.data();
        for (uint32_t i = 0; i < indexes_.size(); ++i) {
          indexes_[i] = range->start + (i / offset_count_);
        }
      } else {
        std::vector<uint32_t> res = std::move(rm).TakeAsIndexVector();
        row_ = 0;
        row_end_ = static_cast<uint32_t>(res.size());

        offset_count_ = raw_offset_count_ + 1;
        indexes_.resize(res.size() * offset_count_);
        indexes_ptr_ = indexes_.data();
        for (uint32_t i = 0; i < indexes_.size(); ++i) {
          indexes_[i] = res[i / offset_count_];
        }
      }
    }
    for (uint32_t i = 0; i < table_->columns_.size(); ++i) {
      uint32_t offset = column_states_[i].offset;
      if (PERFETTO_LIKELY(offset == std::numeric_limits<uint32_t>::max())) {
        column_states_[i].callback =
            column_states_[i].callback_options[!is_range];
        continue;
      }
      uint32_t* s = indexes_.data() + offset;
      uint32_t* e = indexes_.data() + indexes_.size();
      uint32_t overlay_index = table_->columns_[i].overlay_index();
      if (table_->overlay_layers_[overlay_index]) {
        table_->overlay_layers_[overlay_index]->Flatten(s, e, offset_count_);
      }
      if (table_->null_layers_[i]) {
        table_->null_layers_[i]->Flatten(s, e, offset_count_);
      }
      column_states_[i].callback =
          column_states_[i].callback_options[kDirectNumber];
    }
  }

  void Next() {
    indexes_ptr_ += offset_count_;
    row_++;
  }

  bool IsEof() const { return row_ >= row_end_; }

  template <typename C>
  void Column(uint32_t i, const C& callback) {
    ColumnState& state = column_states_[i];
    state.callback({callback, *this}, state);
  }

  std::vector<Constraint>& Constraints_OnlyChangeValues() {
    return query_.constraints;
  }

  const Query& query() const { return query_; }

  Query TakeQuery() && { return std::move(query_); }

 private:
  struct ColumnState;
  struct CallbackContext {
    const Callback& callback;
    const Cursor& cursor;
  };
  using RawFn = void(const CallbackContext& callback, const ColumnState&);
  enum ColumnOffsetType : uint32_t {
    kRowNumber = 0,
    kIndexNumber,
    kDirectNumber,
    kMax = kDirectNumber,
  };
  struct ColumnState {
    column::StorageLayer::StoragePtr ptr;
    uint32_t offset;
    RawFn* callback;
    std::array<RawFn*, ColumnOffsetType::kMax + 1> callback_options;
  };

  Cursor(const Table& table, Query query)
      : pool_(table.string_pool()), table_(&table), query_(std::move(query)) {}

  template <typename T>
  static constexpr uint32_t StorageVariantIndex() {
    return base::variant_index<column::StorageLayer::StoragePtr, T>();
  }

  template <typename C, bool is_nullable>
  static std::array<RawFn*, ColumnOffsetType::kMax + 1> GetCallback(
      size_t index) {
    return {
        GetCallback<kRowNumber, C, is_nullable>(index),
        GetCallback<kIndexNumber, C, is_nullable>(index),
        GetCallback<kDirectNumber, C, is_nullable>(index),
    };
  }

  template <ColumnOffsetType type, typename C, bool is_nullable>
  static RawFn* GetCallback(size_t index) {
    switch (index) {
      case StorageVariantIndex<column::StorageLayer::Id>():
        return &OnCallback<type, C, column::StorageLayer::Id, is_nullable>;
      case StorageVariantIndex<const int64_t*>():
        return &OnCallback<type, C, int64_t, is_nullable>;
      case StorageVariantIndex<const int32_t*>():
        return &OnCallback<type, C, int32_t, is_nullable>;
      case StorageVariantIndex<const uint32_t*>():
        return &OnCallback<type, C, uint32_t, is_nullable>;
      case StorageVariantIndex<const double*>():
        return &OnCallback<type, C, double, is_nullable>;
      case StorageVariantIndex<const StringPool::Id*>():
        return &OnCallback<type, C, StringPool::Id, false>;
    }
    PERFETTO_FATAL("For GCC");
  }

  template <ColumnOffsetType type, typename C, typename T, bool is_nullable>
  static void OnCallback(const CallbackContext& c, const ColumnState& state) {
    uint32_t idx;
    if constexpr (type == kRowNumber) {
      idx = c.cursor.row_;
    } else if constexpr (type == kIndexNumber) {
      idx = c.cursor.indexes_ptr_[c.cursor.raw_offset_count_];
    } else {
      idx = c.cursor.indexes_ptr_[state.offset];
    }
    if constexpr (std::is_same_v<T, StringPool::Id>) {
      static_assert(!is_nullable);
      auto id = std::get<const StringPool::Id*>(state.ptr)[idx];
      if (id == StringPool::Id::Null()) {
        static_cast<const C&>(c.callback).OnNull();
      } else {
        static_cast<const C&>(c.callback).On(c.cursor.pool_->Get(id).c_str());
      }
    } else {
      if constexpr (is_nullable) {
        if (idx == std::numeric_limits<uint32_t>::max()) {
          static_cast<const C&>(c.callback).OnNull();
          return;
        }
      }
      if constexpr (std::is_same_v<T, column::StorageLayer::Id>) {
        static_cast<const C&>(c.callback).On(idx);
      } else {
        T value = std::get<const T*>(state.ptr)[idx];
        static_cast<const C&>(c.callback).On(value);
      }
    }
  }

  const StringPool* pool_ = nullptr;
  const Table* table_ = nullptr;
  Query query_;
  bool try_id_search_ = false;

  std::vector<ColumnState> column_states_;
  uint32_t raw_offset_count_ = 0;

  std::vector<uint32_t> indexes_;
  uint32_t* indexes_ptr_ = nullptr;

  uint32_t row_ = 0;
  uint32_t row_end_ = 0;
  uint32_t offset_count_ = 0;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_DB_CURSOR_H_
