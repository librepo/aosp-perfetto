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

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/public/compiler.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/column/data_layer.h"
#include "src/trace_processor/db/column/overlay_layer.h"
#include "src/trace_processor/db/column/storage_layer.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/db/column_storage_overlay.h"

namespace perfetto::trace_processor {

// Represents a table of data with named, strongly typed columns.
class Table {
 public:
  // Helper class storing the schema of the table. This allows decisions to be
  // made about operations on the table without materializing the table - this
  // may be expensive for dynamically computed tables.
  //
  // Subclasses of Table usually provide a method (named Schema()) to statically
  // generate an instance of this class.
  struct Schema {
    struct Column {
      std::string name;
      SqlValue::Type type;
      bool is_id;
      bool is_sorted;
      bool is_hidden;
      bool is_set_id;
    };
    std::vector<Column> columns;
  };

  virtual ~Table();

  // We explicitly define the move constructor here because we need to update
  // the Table pointer in each column in the table.
  Table(Table&& other) noexcept { *this = std::move(other); }
  Table& operator=(Table&& other) noexcept;

  // Adds an index onto column.
  // Returns an error if index already exists and `!replace`.
  base::Status CreateIndex(const std::string& name,
                           std::vector<uint32_t> col_idxs,
                           bool replace);

  // Returns whether an index on all columns in |cols| exists.
  bool HasIndex(const std::vector<uint32_t>& cols) const {
    return GetIndex(cols).has_value();
  }

  // Removes index from the table.
  // Returns an error if index doesn't exist.
  base::Status DropIndex(const std::string& name);

  // Creates a copy of this table.
  Table Copy() const;

  // Looks for a column in a table.
  // TODO(mayzner): This is not a long term function, it should be used with
  // caution.
  std::optional<uint32_t> ColumnIdxFromName(const std::string& col_name) const {
    auto x = std::find_if(
        columns_.begin(), columns_.end(),
        [col_name](const ColumnLegacy& col) { return col_name == col.name(); });
    return x == columns_.end() ? std::nullopt
                               : std::make_optional(x->index_in_table());
  }

  uint32_t row_count() const { return row_count_; }
  const std::vector<ColumnLegacy>& columns() const { return columns_; }
  StringPool* string_pool() const { return string_pool_; }

  const std::vector<RefPtr<column::StorageLayer>>& storage_layers() const {
    return storage_layers_;
  }
  const std::vector<RefPtr<column::OverlayLayer>>& null_layers() const {
    return null_layers_;
  }

 protected:
  Table(StringPool*,
        uint32_t row_count,
        std::vector<ColumnLegacy>,
        std::vector<ColumnStorageOverlay>);

  void CopyLastInsertFrom(const std::vector<ColumnStorageOverlay>& overlays) {
    PERFETTO_DCHECK(overlays.size() <= overlays_.size());

    // Add the last inserted row in each of the parent row maps to the
    // corresponding row map in the child.
    for (uint32_t i = 0; i < overlays.size(); ++i) {
      const ColumnStorageOverlay& other = overlays[i];
      overlays_[i].Insert(other.Get(other.size() - 1));
    }
  }

  void IncrementRowCountAndAddToLastOverlay() {
    // Also add the index of the new row to the identity row map and increment
    // the size.
    overlays_.back().Insert(row_count_++);
  }

  void OnConstructionCompleted(
      std::vector<RefPtr<column::StorageLayer>> storage_layers,
      std::vector<RefPtr<column::OverlayLayer>> null_layers,
      std::vector<RefPtr<column::OverlayLayer>> overlay_layers);

  ColumnLegacy* GetColumn(uint32_t index) { return &columns_[index]; }

  const std::vector<ColumnStorageOverlay>& overlays() const {
    return overlays_;
  }

 private:
  friend class ColumnLegacy;
  friend class TableCursorBase;
  template <typename C>
  friend class TableCursor;
  friend class QueryExecutor;

  struct ColumnIndex {
    std::string name;
    std::vector<uint32_t> columns;
    std::vector<uint32_t> index;
  };

  void CreateChains() const;
  Table CopyExceptOverlays() const;

  std::optional<column::DataLayerChain::OrderedIndices> GetIndex(
      const std::vector<uint32_t>& cols) const;

  RowMap QueryToRowMap(const Query&) const;

  void ApplyDistinct(const Query&, RowMap*) const;
  void ApplySort(const Query&, RowMap*) const;

  RowMap TryApplyIndex(const std::vector<Constraint>&,
                       uint32_t& cs_offset) const;

  const column::DataLayerChain& ChainForColumn(uint32_t col_idx) const {
    return *chains_[col_idx];
  }

  bool ShouldTryIdSearch(const Query&) const;
  PERFETTO_ALWAYS_INLINE bool TryIdSearch(const std::vector<Constraint>& cs,
                                          uint32_t& start,
                                          uint32_t& end) const {
    // See comment in Table::QueryToRowMap for info on this.
    if (PERFETTO_UNLIKELY(chains_.size() != columns_.size())) {
      CreateChains();
    }
    if (cs.front().value.type != SqlValue::Type::kLong) {
      return false;
    }
    auto row = static_cast<uint32_t>(cs.front().value.AsLong());
    if (row >= row_count()) {
      start = 0;
      end = 0;
      return true;
    }
    for (uint32_t i = 1; i < cs.size(); i++) {
      const Constraint& c = cs[i];
      switch (ChainForColumn(c.col_idx).SingleSearch(c.op, c.value, row)) {
        case SingleSearchResult::kNoMatch:
          start = 0;
          end = 0;
          return true;
        case SingleSearchResult::kMatch:
          continue;
        case SingleSearchResult::kNeedsFullSearch:
          return false;
      }
    }
    start = row;
    end = row + 1;
    return true;
  }

  StringPool* string_pool_ = nullptr;
  uint32_t row_count_ = 0;
  std::vector<ColumnStorageOverlay> overlays_;
  std::vector<ColumnLegacy> columns_;

  std::vector<RefPtr<column::StorageLayer>> storage_layers_;
  std::vector<RefPtr<column::OverlayLayer>> null_layers_;
  std::vector<RefPtr<column::OverlayLayer>> overlay_layers_;
  mutable std::vector<std::unique_ptr<column::DataLayerChain>> chains_;

  std::vector<ColumnIndex> indexes_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_DB_TABLE_H_
