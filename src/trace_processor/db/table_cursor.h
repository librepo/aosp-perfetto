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

#ifndef SRC_TRACE_PROCESSOR_DB_TABLE_CURSOR_H_
#define SRC_TRACE_PROCESSOR_DB_TABLE_CURSOR_H_

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column/storage_layer.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/db/table_cursor_base.h"

namespace perfetto::trace_processor {

// Allows efficient repeated iteration over a Table for a given query.
//
// Motivation:
// This class exists because it's common with tables to query a table with the
// same set of constraints and order bys. The naive approach would be to just
// reexecute the whole query every time. However, this is highly inefficent as
// there is a lot of code which we could execute once and reuse many times.
//
// Usage:
// // Setup `query` as required.
// Query query;
//
// // Do this once.
// MySpecialVisitor vistor;
// TableCursor<MySpecialVisitor> c(table, std::move(query));
//
// // Do this as many times as is necessary.
// for (auto& c : c.Constraints_OnlyChangeValues()) {
//   // Change `c.value` as required.
// }
// c.Filter();
// for (; !c.IsEof(); c.Next()) {
//   c.Column(0, visitor);
//   c.Column(1, visitor);
//   // Get values for other columns as necessary.
// }
template <typename V>
class TableCursor : public TableCursorBase {
 public:
  // Creates the Cursor on `table` to execute the given `query`.
  PERFETTO_NO_INLINE TableCursor(const Table& table, V& visitor, Query query)
      : TableCursorBase(table, visitor, std::move(query)) {
    // The below code sets up the "bytecode" for executing queries to minimise
    // any decision making which needs to be done in `Filter`. Instead we try to
    // do as much work here as possible. Specifically we compute here the
    // two options for visitor functions depending on the type of the column:
    // the final decision is made in visit depending on whether a range or a
    // index vector is returned from Query.
    for (uint32_t cidx = 0; cidx < table.columns().size(); ++cidx) {
      if (!query_.IsColumnUsed(cidx)) {
        continue;
      }
      size_t type_idx = column_states_[cidx].ptr.index();
      uint32_t oidx = table.columns()[cidx].overlay_index();
      if (table.null_layers_[cidx] != nullptr) {
        column_visitor_fns_.emplace_back(ColumnVisitorFn{
            cidx, GetVisitorFn<ColumnOffsetType::kDirectNullable>(type_idx),
            GetVisitorFn<ColumnOffsetType::kDirectNullable>(type_idx)});
      } else if (table.overlay_layers_[oidx] != nullptr) {
        column_visitor_fns_.emplace_back(ColumnVisitorFn{
            cidx, GetVisitorFn<ColumnOffsetType::kDirect>(type_idx),
            GetVisitorFn<ColumnOffsetType::kDirect>(type_idx)});
      } else {
        column_visitor_fns_.emplace_back(ColumnVisitorFn{
            cidx, GetVisitorFn<ColumnOffsetType::kRow>(type_idx),
            GetVisitorFn<ColumnOffsetType::kIndex>(type_idx)});
      }
    }
  }

 private:
  template <typename T>
  static constexpr uint32_t StorageVariantIndex() {
    return base::variant_index<column::StorageLayer::StoragePtr, T>();
  }

  template <ColumnOffsetType type>
  static VisitorFn* GetVisitorFn(size_t index) {
    switch (index) {
      case StorageVariantIndex<column::StorageLayer::Id>():
        return &OnVisit<type, column::StorageLayer::Id>;
      case StorageVariantIndex<const int64_t*>():
        return &OnVisit<type, int64_t>;
      case StorageVariantIndex<const int32_t*>():
        return &OnVisit<type, int32_t>;
      case StorageVariantIndex<const uint32_t*>():
        return &OnVisit<type, uint32_t>;
      case StorageVariantIndex<const double*>():
        return &OnVisit<type, double>;
      case StorageVariantIndex<const StringPool::Id*>():
        return &OnVisit<type, StringPool::Id>;
    }
    PERFETTO_FATAL("For GCC");
  }

  template <ColumnOffsetType type, typename T>
  static void OnVisit(const TableCursorBase& raw_cursor,
                      Visitor& raw_visitor,
                      const ColumnState& state) {
    const auto& cursor = static_cast<const TableCursor<V>&>(raw_cursor);
    auto& visitor = static_cast<V&>(raw_visitor);
    uint32_t idx;
    if constexpr (type == kRow) {
      idx = cursor.row_;
    } else if constexpr (type == kIndex) {
      idx = cursor.indices_ptr_[cursor.raw_indices_per_row_];
    } else if constexpr (type == kDirect) {
      idx = cursor.indices_ptr_[state.offset];
    } else {
      idx = cursor.indices_ptr_[state.offset];
      if (idx == std::numeric_limits<uint32_t>::max()) {
        visitor.Visit(std::nullopt);
        return;
      }
    }
    if constexpr (std::is_same_v<T, StringPool::Id>) {
      auto id = std::get<const StringPool::Id*>(state.ptr)[idx];
      if (id == StringPool::Id::Null()) {
        visitor.Visit(std::nullopt);
      } else {
        visitor.Visit(id, cursor.pool_->Get(id).c_str());
      }
    } else {
      if constexpr (std::is_same_v<T, column::StorageLayer::Id>) {
        visitor.Visit(idx);
      } else {
        visitor.Visit(std::get<const T*>(state.ptr)[idx]);
      }
    }
  }
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_DB_TABLE_CURSOR_H_
