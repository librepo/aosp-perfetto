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

#ifndef SRC_TRACE_PROCESSOR_DB_TABLE_H_
#define SRC_TRACE_PROCESSOR_DB_TABLE_H_

#include <stdint.h>

#include <limits>
#include <numeric>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "src/trace_processor/db/column.h"

namespace perfetto {
namespace trace_processor {

// Represents a table of data with named, strongly typed columns.
class Table {
 public:
  // Iterator over the rows of the table.
  class Iterator {
   public:
    Iterator(const Table* view) : view_(view) {}

    bool Next() { return ++idx_ < view_->size(); }

    // Returns the value at the current row for column |col_idx|.
    base::Optional<int64_t> Get(uint32_t col_idx) {
      return view_->columns_[col_idx].Get(idx_);
    }

   private:
    const Table* view_ = nullptr;
    uint32_t idx_ = std::numeric_limits<uint32_t>::max();
  };

  // We explicitly define the move constructor here because we need to update
  // the Table pointer in each column in the table.
  Table(Table&& other) noexcept { *this = std::move(other); }
  Table& operator=(Table&& other) noexcept {
    row_maps_ = std::move(other.row_maps_);
    columns_ = std::move(other.columns_);
    size_ = other.size_;
    for (Column& col : columns_) {
      col.table_ = this;
    }
    return *this;
  }

  // Filters the Table using the specified filter constraints.
  Table Filter(const std::vector<Constraint>& cs) const {
    // TODO(lalitm): we can add optimizations here depending on whether this is
    // an lvalue or rvalue.

    // Create a RowMap indexing all rows and filter this down to the rows which
    // meet all the constraints.
    RowMap rm(BitVector(size_, true));
    for (const Constraint& c : cs) {
      columns_[c.idx].FilterInto(c.op, c.value, &rm);
    }

    // Return a copy of this table with the RowMaps using the computed filter
    // RowMap and with the updated size.
    Table table(*this);
    for (RowMap& map : table.row_maps_) {
      map.Apply(rm);
    }
    table.size_ = rm.size();
    return table;
  }

  // Sorts the Table using the specified order by constraints.
  Table Sort(const std::vector<Order>& od) const {
    // TODO(lalitm): we can add optimizations here depending on whether this is
    // an lvalue or rvalue.

    // Build an index vector with all the indices for the first |size_| rows.
    std::vector<uint32_t> idx(size_);
    std::iota(idx.begin(), idx.end(), 0);

    // Sort the row indices according to the given order by constraints.
    std::sort(idx.begin(), idx.end(), [this, &od](uint32_t a, uint32_t b) {
      for (const Order& o : od) {
        int cmp = o.desc ? columns_[o.idx].Compare(b, a)
                         : columns_[o.idx].Compare(a, b);
        if (cmp != 0)
          return cmp < 0;
      }
      return false;
    });

    // Return a copy of this table with the RowMaps using the computed ordered
    // RowMap.
    RowMap rm(std::move(idx));
    Table table(*this);
    for (RowMap& map : table.row_maps_) {
      map.Apply(rm);
    }
    return table;
  }

  // Joins |this| table with the |other| table using the values of column |left|
  // of |this| table to lookup the row in |right| column of the |other| table.
  //
  // Concretely, for each row in the returned table we lookup the value of
  // |left| in |right|. The found row is used as the values for |other|'s
  // columns in the returned table.
  //
  // This means we obtain the following invariants:
  //  1. this->size() == ret->size()
  //  2. this->Rows()[i].Get(j) == ret->Rows()[i].Get(j)
  //
  // It also means there are few restrictions on the data in |left| and |right|:
  //  * |left| is not allowed to have any nulls.
  //  * |left|'s values must exist in |right|
  Table LookupJoin(JoinKey left, const Table& other, JoinKey right) {
    // The join table will have the same size and RowMaps as the left (this)
    // table because the left column is indexing the right table.
    Table table(nullptr);
    table.size_ = size_;
    table.row_maps_ = row_maps_;

    for (const Column& col : columns_) {
      // We skip id columns as they are misleading on join tables.
      if (strcmp(col.name_, "id") == 0)
        continue;
      table.columns_.emplace_back(col, &table, table.columns_.size(),
                                  col.row_map_idx_);
    }

    const Column& left_col = columns_[left.idx];
    const Column& right_col = other.columns_[right.idx];

    // For each index in the left column, retrieve the index of the row inside
    // the RowMap of the right column. By getting the index of the row rather
    // than the row number itself, we can call |Apply| on the other RowMaps
    // in the right table.
    std::vector<uint32_t> indices(size_);
    for (uint32_t i = 0; i < size_; ++i) {
      base::Optional<int64_t> val = left_col.Get(i);
      PERFETTO_CHECK(val.has_value());
      indices[i] = right_col.IndexOf(static_cast<uint32_t>(val.value()));
    }

    // Apply the computed RowMap to each of the right RowMaps, adding it to the
    // join table as we go.
    RowMap rm(std::move(indices));
    for (const RowMap& ot : other.row_maps_) {
      table.row_maps_.emplace_back(ot);
      table.row_maps_.back().Apply(rm);
    }

    uint32_t left_row_maps_size = static_cast<uint32_t>(row_maps_.size());
    for (const Column& col : other.columns_) {
      // We skip id columns as they are misleading on join tables.
      if (strcmp(col.name_, "id") == 0)
        continue;

      // Ensure that we offset the RowMap index by the number of RowMaps in the
      // left table.
      table.columns_.emplace_back(col, &table, table.columns_.size(),
                                  col.row_map_idx_ + left_row_maps_size);
    }
    return table;
  }

  // Returns the name of the column at index |idx| in the Table.
  const char* ColumnName(uint32_t idx) const { return columns_[idx].name(); }

  // Returns the number of columns in the Table.
  uint32_t ColumnCount() const {
    return static_cast<uint32_t>(columns_.size());
  }

  // Returns an iterator into the Table.
  Iterator Rows() const { return Iterator(this); }

  uint32_t size() const { return size_; }
  const std::vector<RowMap>& row_maps() const { return row_maps_; }

 protected:
  explicit Table(const Table* parent) {
    if (!parent)
      return;

    // If this table has a parent, the copy over all the column but with all
    // the RowMaps empty.
    for (uint32_t i = 0; i < parent->row_maps_.size(); ++i)
      row_maps_.emplace_back(BitVector());
    for (const Column& col : parent->columns_)
      columns_.emplace_back(col, this, columns_.size(), col.row_map_idx_);
  }

  std::vector<RowMap> row_maps_;
  std::vector<Column> columns_;
  uint32_t size_ = 0;

 private:
  friend class Column;

  // We explicitly define the copy constructor here because we need to change
  // the Table pointer in each column to the Table being copied into.
  Table(const Table& other) { *this = other; }
  Table& operator=(const Table& other) {
    row_maps_ = other.row_maps_;
    size_ = other.size_;
    for (const Column& col : other.columns_)
      columns_.emplace_back(col, this, columns_.size(), col.row_map_idx_);
    return *this;
  }
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_TABLE_H_
