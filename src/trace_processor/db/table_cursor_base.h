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

#ifndef SRC_TRACE_PROCESSOR_DB_TABLE_CURSOR_BASE_H_
#define SRC_TRACE_PROCESSOR_DB_TABLE_CURSOR_BASE_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "perfetto/public/compiler.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column/storage_layer.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/db/table.h"

namespace perfetto::trace_processor {

// Abstract base class for TableVisitor<V>; please see documentation of
// TableVisitor<V>.
//
// This class exists to reduce the binary size bloat caused by use of templates:
// all the non-templated code lives here.
class TableCursorBase {
 public:
  // Visitor class for each cell on the cursor. The approrpiate `Visit` function
  // will be called when `Column` is called, depending on the type of the
  // column.
  //
  // Note: it's *strongly* recommended that as little work in the `Visit`
  // functions as possible as these functions will be instantiated multiple
  // times, causing binary size bloat if not careful.
  struct Visitor {
    // Note: implementations MUST define all functions below; these function
    // is declared but *not* defined so linker errors will be thrown if not
    // defined.
    void Visit(StringPool::Id, const char*);
    void Visit(double);
    void Visit(int32_t);
    void Visit(uint32_t);
    void Visit(int64_t);
    void Visit(std::nullopt_t);
  };

  // Executes the query passed in the constructor. The state of this cursor
  // will be set to allow calling `Next`, `IsEof` and `Column` in a loop.
  //
  // See documentation of TableVisitor<V> for usage of this function.
  PERFETTO_ALWAYS_INLINE void Execute() {
    bool id_search;
    if (PERFETTO_LIKELY(try_id_search_)) {
      id_search = table_->TryIdSearch(query_.constraints, row_start_, row_end_);
    } else {
      id_search = false;
    }
    if (PERFETTO_LIKELY(id_search)) {
      indices_per_row_ = raw_indices_per_row_;
      is_range_ = true;

      indices_.resize(indices_per_row_);
      std::fill(indices_.begin(), indices_.end(), row_start_);
    } else {
      RowMap rm = table_->QueryToRowMap(query_);
      is_range_ = rm.IsRange();
      if (PERFETTO_LIKELY(is_range_)) {
        const Range* range = rm.GetIfRange();
        row_start_ = range->start;
        row_end_ = range->end;
        indices_per_row_ = raw_indices_per_row_;

        indices_.resize(range->size() * indices_per_row_);
        for (uint32_t i = 0; i < indices_.size(); ++i) {
          indices_[i] = row_start_ + (i / indices_per_row_);
        }
      } else {
        std::vector<uint32_t> res = std::move(rm).TakeAsIndexVector();
        row_start_ = 0;
        row_end_ = static_cast<uint32_t>(res.size());
        indices_per_row_ = raw_indices_per_row_ + 1;

        indices_.resize(res.size() * indices_per_row_);
        for (uint32_t i = 0; i < indices_.size(); ++i) {
          indices_[i] = res[i / indices_per_row_];
        }
      }
    }
    row_ = row_start_;
    indices_ptr_ = indices_.data();

    const auto* indices_end = indices_.data() + indices_.size();
    for (const auto& c : column_visitor_fns_) {
      column_states_[c.column_index].visitor_fn =
          is_range_ ? c.range_visitor_fn : c.index_visitor_fn;
    }
    for (const auto& o : overlays_) {
      table_->overlay_layers_[o.overlay_index]->Flatten(
          indices_ptr_ + o.offset, indices_end, indices_per_row_);
    }
    for (const auto& c : copies_) {
      for (auto* it = indices_ptr_; it != indices_end; it += indices_per_row_) {
        it[c.dest_offset] = it[c.source_offset];
      }
    }
    for (const auto& n : nulls_) {
      table_->null_layers_[n.column_index]->Flatten(
          indices_ptr_ + n.offset, indices_end, indices_per_row_);
    }
  }

  // Advances the cursor to the next row.
  PERFETTO_ALWAYS_INLINE void Next() {
    row_++;
    indices_ptr_ += indices_per_row_;
  }

  // Returns whether the cursor has reached the end.
  PERFETTO_ALWAYS_INLINE bool IsEof() const { return row_ >= row_end_; }

  // For the column at index `i`, calls the appropriate `Visit` function on
  // `visitor` (based on the type of the column) with the value of that column
  // at the current row.
  PERFETTO_ALWAYS_INLINE void Column(uint32_t i) const {
    const ColumnState& state = column_states_[i];
    state.visitor_fn(*this, *visitor_, state);
  }

  // Returns the row number of the current row the cursor points to.
  PERFETTO_ALWAYS_INLINE uint32_t RowNumber() const {
    return is_range_ ? row_ : indices_ptr_[raw_indices_per_row_];
  }

  // Returns the query passed in the constructor.
  const Query& query() const { return query_; }

  // Returns the mutable constraint set used for querying in this cursor for
  // the purpose of updating the `value` field of each constraint.
  //
  // Note: callers MUST NOT modify any other field in the constraint; it is
  // undefined behaviour to do so.
  std::vector<Constraint>& Constraints_OnlyChangeValues() {
    return query_.constraints;
  }

  // Consumes the cursor and returns the query held.
  Query TakeQuery() && { return std::move(query_); }

 protected:
  enum ColumnOffsetType : uint32_t {
    kRow = 0,
    kIndex,
    kDirect,
    kDirectNullable,
  };
  struct OverlayState {
    std::optional<uint32_t> flatten_idx;
    std::optional<uint32_t> final_idx;
  };
  struct ColumnState;
  using VisitorFn = void(const TableCursorBase&, Visitor&, const ColumnState&);

  TableCursorBase(const Table& table, Visitor&, Query query);

  const StringPool* pool_ = nullptr;
  const Table* table_ = nullptr;
  Visitor* visitor_ = nullptr;
  Query query_;
  bool try_id_search_ = false;

  // Computed in the construator and `Filter` to be used by `Column` to call
  // the correct `Visitor::Visit` method with the right value.
  struct ColumnState {
    column::StorageLayer::StoragePtr ptr;
    uint32_t offset;
    VisitorFn* visitor_fn;
  };
  std::vector<ColumnState> column_states_;

  // Computed in the construtor to be used in `Filter` to decide the value of
  // ColumnState::visitor_fn for each column.
  struct ColumnVisitorFn {
    uint32_t column_index;
    VisitorFn* range_visitor_fn;
    VisitorFn* index_visitor_fn;
  };
  std::vector<ColumnVisitorFn> column_visitor_fns_;

  // Computed in the constructor to tell `Filter` to flatten the overlay at
  // `overlay_index` to the appropriate offset in `indices_`.
  struct OverlayFlatten {
    uint32_t overlay_index;
    uint32_t offset;
  };
  std::vector<OverlayFlatten> overlays_;

  // Computed in the constructor to tell `Filter` to Make of copy of each index
  // at `Indices::source_offset` to `Indices::dest_offset` in `indices_`.
  struct IndicesCopy {
    uint32_t source_offset;
    uint32_t dest_offset;
  };
  std::vector<IndicesCopy> copies_;

  // Computed in the constructor to tell `Filter` to flatten the null overlay
  // for column `column_index` to the appropriate offset in `indices_`.
  struct NullFlatten {
    uint32_t column_index;
    uint32_t offset;
  };
  std::vector<NullFlatten> nulls_;

  // The key structure which makes everything possible. A flat vector which
  // encodes *all* the information for iterating over the table.
  //
  // Specifically, this contains, for each column which has a null overlay or
  // shared overlay, the fully translated index to offset in storage. It also
  // contains the row number if the result of Filter was an index vector.
  std::vector<uint32_t> indices_;
  uint32_t* indices_ptr_ = nullptr;

  // Computed in the constructor to determine how many entries in `indices_` are
  // used by columns for each row.
  uint32_t raw_indices_per_row_ = 0;

  // Computed in the constructor to determine how many entries in `indices_` are
  // used for each row. This is really `raw_indices_per_row_` + 1 if the query
  // result was an index vector in Filter or just `raw_indices_per_row_` if we
  // the query result was a range.
  uint32_t indices_per_row_ = 0;

  // Whether the query result is a range or an index.
  bool is_range_ = false;

  // * If query result is a range, the start row/current row and end row
  //   respctively.
  // * If the query result is an index vector, just information about the number
  //   of output rows.
  uint32_t row_start_ = 0;
  uint32_t row_ = 0;
  uint32_t row_end_ = 0;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_DB_TABLE_CURSOR_BASE_H_
