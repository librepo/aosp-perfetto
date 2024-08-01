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

#include <cstddef>
#include <cstdint>
#include <limits>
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
    void OnString(const char*);
    void OnDouble(double);
    void OnLong(int64_t);
    void OnNull();
  };

  explicit Cursor(const StringPool& pool) : pool_(&pool) {}

  // Reexecutes the query held by this cursor.
  PERFETTO_ALWAYS_INLINE void Execute(const Table* table) {
    raw_offset_count_ = 0;
    if (query_.constraints.empty()) {
      range_row_number_ = 0;
      range_row_number_end_ = table->row_count();
    } else {
      range_row_number_ = table->QueryToSingleRow(query_.constraints);
      range_row_number_end_ = range_row_number_ + 1;
    }
    is_range_ = true;
    // for (uint32_t i = 0; i < table->columns().size(); ++i) {
    //   uint32_t overlay_index = table->columns_[i].overlay_index();
    //   column_states_[i].offset =
    //       (table->overlay_layers_[overlay_index] || table->null_layers_[i])
    //       &&
    //               query_.IsColumnUsed(i)
    //           ? raw_offset_count_++
    //           : std::numeric_limits<uint32_t>::max();
    // }

    // RowMap rm = table->QueryToRowMap(query_);
    // is_range_ = rm.IsRange();
    // uint32_t offset_count = OffsetCount();

    // if (is_range_) {
    //   const Range* range = rm.GetIfRange();
    //   // indexes_.resize(range->size() * offset_count);
    //   // indexes_ptr_ = indexes_.data();
    //   // for (uint32_t i = 0; i < table->columns_.size(); ++i) {
    //   //   uint32_t offset = column_states_[i].offset;
    //   //   if (offset == std::numeric_limits<uint32_t>::max()) {
    //   //     continue;
    //   //   }
    //   //   std::vector<Token> tokens;
    //   //   tokens.reserve(range->size());
    //   //   for (uint32_t r = range->start; r < range->end; ++r) {
    //   //     tokens.emplace_back(Token{r, r});
    //   //   }
    //   //   uint32_t overlay_index = table->columns_[i].overlay_index();
    //   //   if (table->overlay_layers_[overlay_index]) {
    //   //     table->overlay_layers_[overlay_index]->Flatten(tokens);
    //   //   }
    //   //   if (table->null_layers_[i]) {
    //   //     table->null_layers_[i]->Flatten(tokens);
    //   //   }
    //   //   for (uint32_t r = 0; r < range->size(); ++r) {
    //   //     indexes_[r * offset_count + offset] = tokens[r].index;
    //   //   }
    //   // }
    //   range_row_number_ = range->start;
    //   range_row_number_end_ = range->end;
    //   return;
    // }
    // std::vector<uint32_t> res = std::move(rm).TakeAsIndexVector();
    // indexes_.resize(res.size() * offset_count);
    // indexes_ptr_ = indexes_.data();
    // for (uint32_t i = 0; i < table->columns_.size(); ++i) {
    //   uint32_t offset = column_states_[i].offset;
    //   if (offset == std::numeric_limits<uint32_t>::max()) {
    //     continue;
    //   }
    //   std::vector<Token> tokens;
    //   tokens.reserve(res.size());
    //   for (uint32_t r : res) {
    //     tokens.emplace_back(Token{r, r});
    //   }
    //   uint32_t overlay_index = table->columns_[i].overlay_index();
    //   if (table->overlay_layers_[overlay_index]) {
    //     table->overlay_layers_[overlay_index]->Flatten(tokens);
    //   }
    //   if (table->null_layers_[i]) {
    //     table->null_layers_[i]->Flatten(tokens);
    //   }
    //   for (uint32_t r = 0; r < tokens.size(); ++r) {
    //     indexes_[r * offset_count + offset] = tokens[r].index;
    //   }
    // }
    // for (uint32_t r = 0; r < res.size(); ++r) {
    //   indexes_[r * offset_count + raw_offset_count_] = res[r];
    // }
  }

  template <typename C>
  void UpdateTable(const Table* table) {
    PERFETTO_CHECK(table->columns().size() < 64);
    column_states_.resize(
        table->columns().size(),
        ColumnState{{}, std::numeric_limits<uint32_t>::max(), nullptr});

    for (uint32_t i = 0; i < table->columns().size(); ++i) {
      column_states_[i].ptr = table->storage_layers_[i]->GetStoragePtr();
      size_t type_index = column_states_[i].ptr.index();
      column_states_[i].raw_callback = table->null_layers_[i]
                                           ? GetCallback<C, true>(type_index)
                                           : GetCallback<C, false>(type_index);
    }
  }

  void Next() {
    indexes_ptr_ += OffsetCount();
    range_row_number_++;
  }

  bool IsEof() {
    return is_range_ ? range_row_number_ >= range_row_number_end_
                     : indexes_ptr_ >= indexes_.data() + indexes_.size();
  }

  template <typename C>
  void Column(uint32_t i, const C& callback) {
    ColumnState& state = column_states_[i];
    uint32_t raw_offset = state.offset;
    uint32_t offset =
        raw_offset == std::numeric_limits<uint32_t>::max()
            ? (is_range_ ? range_row_number_ : indexes_ptr_[raw_offset_count_])
            : indexes_ptr_[raw_offset];
    state.raw_callback({callback, *pool_}, state.ptr, offset);
  }

  Query& query() { return query_; }

 private:
  struct CallbackContext {
    const Callback& callback;
    const StringPool& pool;
  };
  using RawFn = void(const CallbackContext& callback,
                     column::StorageLayer::StoragePtr,
                     uint32_t idx);
  struct ColumnState {
    column::StorageLayer::StoragePtr ptr;
    uint32_t offset;
    RawFn* raw_callback;
  };

  template <typename C, bool is_nullable>
  static RawFn* GetCallback(size_t index) {
    using StoragePtr = column::StorageLayer::StoragePtr;
    switch (index) {
      case base::variant_index<StoragePtr, column::StorageLayer::Id>():
        return [](const CallbackContext& ctx, StoragePtr, uint32_t idx) {
          if constexpr (is_nullable) {
            if (idx == std::numeric_limits<uint32_t>::max()) {
              static_cast<const C&>(ctx.callback).OnNull();
              return;
            }
          }
          static_cast<const C&>(ctx.callback).OnLong(idx);
        };
      case base::variant_index<StoragePtr, const int64_t*>():
        return [](const CallbackContext& ctx, StoragePtr ptr, uint32_t idx) {
          if constexpr (is_nullable) {
            if (idx == std::numeric_limits<uint32_t>::max()) {
              static_cast<const C&>(ctx.callback).OnNull();
              return;
            }
          }
          static_cast<const C&>(ctx.callback)
              .OnLong(std::get<const int64_t*>(ptr)[idx]);
        };
      case base::variant_index<StoragePtr, const int32_t*>():
        return [](const CallbackContext& ctx, StoragePtr ptr, uint32_t idx) {
          if constexpr (is_nullable) {
            if (idx == std::numeric_limits<uint32_t>::max()) {
              static_cast<const C&>(ctx.callback).OnNull();
              return;
            }
          }
          static_cast<const C&>(ctx.callback)
              .OnLong(std::get<const int32_t*>(ptr)[idx]);
        };
      case base::variant_index<StoragePtr, const uint32_t*>():
        return [](const CallbackContext& ctx, StoragePtr ptr, uint32_t idx) {
          if constexpr (is_nullable) {
            if (idx == std::numeric_limits<uint32_t>::max()) {
              static_cast<const C&>(ctx.callback).OnNull();
              return;
            }
          }
          static_cast<const C&>(ctx.callback)
              .OnLong(std::get<const uint32_t*>(ptr)[idx]);
        };
      case base::variant_index<StoragePtr, const double*>():
        return [](const CallbackContext& ctx, StoragePtr ptr, uint32_t idx) {
          if constexpr (is_nullable) {
            if (idx == std::numeric_limits<uint32_t>::max()) {
              static_cast<const C&>(ctx.callback).OnNull();
              return;
            }
          }
          static_cast<const C&>(ctx.callback)
              .OnDouble(std::get<const double*>(ptr)[idx]);
        };
      case base::variant_index<StoragePtr, const StringPool::Id*>():
        return [](const CallbackContext& ctx, StoragePtr ptr, uint32_t idx) {
          auto id = std::get<const StringPool::Id*>(ptr)[idx];
          if (id == StringPool::Id::Null()) {
            static_cast<const C&>(ctx.callback).OnNull();
          } else {
            static_cast<const C&>(ctx.callback)
                .OnString(ctx.pool.Get(id).c_str());
          }
        };
    }
    PERFETTO_FATAL("For GCC");
  }

  uint32_t OffsetCount() const { return raw_offset_count_ + !is_range_; }

  const StringPool* pool_ = nullptr;
  Query query_;

  std::vector<ColumnState> column_states_;
  uint32_t raw_offset_count_ = 0;

  uint32_t range_row_number_ = 0;
  uint32_t range_row_number_end_ = 0;
  bool is_range_ = false;

  std::vector<uint32_t> indexes_;
  uint32_t* indexes_ptr_ = nullptr;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_DB_CURSOR_H_
