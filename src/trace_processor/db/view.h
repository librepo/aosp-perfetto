/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_DB_VIEW_H_
#define SRC_TRACE_PROCESSOR_DB_VIEW_H_

#include <stdint.h>

#include <limits>
#include <memory>
#include <numeric>
#include <string>
#include <unordered_map>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/iterator.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/db/typed_column.h"

namespace perfetto {
namespace trace_processor {

class ViewBuilder;
class ViewIterator;

class View {
 public:
  using Builder = ViewBuilder;
  using Iterator = ViewIterator;

  View(View&&) noexcept = default;
  View& operator=(View&&) noexcept = default;

  Table Query(const std::vector<Constraint>& cs,
              const std::vector<Order>& ob,
              const BitVector& cols_used);

  uint32_t GetColumnCount();
  uint32_t EstimateRowCount();

  const std::string& name() const { return name_; }
  const Table::Schema& schema() const { return schema_; }

 private:
  enum class Type {
    kTable,
    kSelectRename,
    kJoinOnceId,
  };
  struct TableWrapper {
    const Table* table;
  };
  struct SelectRenameWrapper {
    std::unique_ptr<View> inner;
    std::vector<Table::ColumnSelectRenameArg> args;
    std::vector<uint32_t> original_col_idx;

    uint32_t OuterToInnerIdx(uint32_t outer_idx) const;
    base::Optional<uint32_t> InnerToOuterIdx(uint32_t inner_idx) const;
  };
  struct JoinWrapper {
    std::unique_ptr<View> left;
    std::unique_ptr<View> right;
    const char* left_join_col;
    const char* right_join_col;
  };
  friend class ViewBuilder;

  View(std::string,
       Type,
       Table::Schema,
       TableWrapper,
       SelectRenameWrapper,
       JoinWrapper);

  std::string name_;
  Type type_ = Type::kTable;
  Table::Schema schema_;

  // If type_ == kTable.
  TableWrapper table_wrapper_{};

  // If type_ == kSelectRename.
  SelectRenameWrapper select_rename_wrapper_{};

  // if type_ == kJoin*.
  JoinWrapper join_wrapper_{};
};

class ViewBuilder {
 public:
  explicit ViewBuilder(const Table*);

  ViewBuilder SelectAndRenameColumns(
      std::vector<Table::ColumnSelectRenameArg> column_map);
  ViewBuilder JoinAtMostOnceId(View,
                               const char* left_col_name,
                               const char* right_col_name);
  View Build(std::string name);

 private:
  explicit ViewBuilder(View);

  View view_;
};

class ViewIterator {
 public:
 private:
  friend class View;
  enum class Type {
    kTable,
    kSelectRename,
    KJoin,
  };

  struct TableWrapper {
    std::unique_ptr<Table> table;
    Table::Iterator iterator;
  };
  struct SelectRenameWrapper {
    std::unique_ptr<ViewIterator> inner;
    std::vector<uint32_t> original_col_idx;
  };
  struct JoinWrapper {
    std::unique_ptr<ViewIterator> left_;
    std::unique_ptr<ViewIterator> right_;
  };

  ViewIterator();
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_VIEW_H_
