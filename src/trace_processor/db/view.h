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

#include <iterator>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/small_vector.h"
#include "perfetto/trace_processor/iterator.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/table.h"

namespace perfetto {
namespace trace_processor {

// Implementation of a "SQL view" on top of trace processor
// columnar tables.
//
// Unlike traditional SQL views, this class does *not* allow
// arbitrary joins. Instead, it only supports joins between
// tables on ids.
//
// Concretely, suppose you have two tables A and B with A having
// a column named b_id containing references to rows in B. This
// class allows defining a view AB which contains the rows of A,
// transparently extended with the columns from B.
//
// We implement this specially in trace processor instead of doing
// this in SQL for a few reasons:
//  1) The views we write using this class are used in highly
//     performance sensitive contexts so avoiding the "virtual table"
//     overhead from SQLite makes a meaningful difference.
//  2) In trace processor, we have more knowledge of the semantics
//     of tables (i.e. ids are unique, sorted and non-null). While
//     we can expose knowledge of some of this context of SQLite,
//     it will never do as good a job of ordering joins as we can
//     do ourselves.
//  3) By looking at which columns are used, we can potentially skip
//     filtering/sorting some tables in the join which can massively
//     speed up queries. Because SQLite lacks the semantic knowledge
//     (see 2), it refuses to skip any join as rows could potentially
//     be filtered out (even though, we know they wouldn't be).
class View {
 public:
  enum JoinFlag : uint32_t {
    kNoFlag = 0,

    kIdAlwaysPresent = 1,
  };
  struct Join {
    Table* table;
    const char* table_name;
    const char* col;

    const char* prev_table_name;
    const char* prev_col;

    uint32_t join_flags;
  };
  struct OutputColumn {
    const char* col_name;
    const char* source_table_name;
    const char* source_col_name;
  };

  View();

  View(const View&) noexcept = delete;
  View& operator=(const View&) = delete;

  View(View&&) noexcept = default;
  View& operator=(View&&) = default;

  virtual ~View();

  base::Status Create(const char* name,
                      Table* root_table,
                      const char* root_table_name,
                      std::vector<Join> joins,
                      std::vector<OutputColumn> columns,
                      View* view);

  Table Query(const std::vector<Constraint>& cs,
              const std::vector<Order>& ob,
              const BitVector& cols_used) const;

  uint32_t GetColumnCount() const;
  uint32_t EstimateRowCount() const;

  const char* name() const { return name_; }
  const Table::Schema& schema() const { return schema_; }

 protected:
  // Constructor variant of Create, exposed for subclasses; any errors will
  // simply be PERFETTO_FATAL-ed.
  View(const char* name,
       Table* root_table,
       const char* root_table_name,
       std::vector<Join> joins,
       std::vector<OutputColumn> columns);

 private:
  // The tables participating in a view laid out in a tree structure.
  //
  // The parent represents the "left" side of the join with each child being a
  // separate table being joined on the "right" side of the join. This structure
  // enforces at the type-system level that each joined table has preceisely one
  // join condition.
  //
  // Note, however, that the same table pointer *can* appear multiple times in
  // different parts of the tree but only when the "name" of the table is also
  // different (by having a different name we can disambiguate which column we
  // need to choose when constructing the final output table).
  struct JoinTreeNode {
    using Children = base::SmallVector<std::unique_ptr<JoinTreeNode>, 2>;

    Table* table;

    base::Optional<uint32_t> join_col_idx;
    base::Optional<uint32_t> parent_join_col_idx;

    uint32_t join_flags;

    Children children;
  };
  struct SourceColumn {
    const JoinTreeNode* node;
    uint32_t source_col_idx;
  };
  class JoinHelper {
   public:
    struct NodeState {
      std::vector<Constraint> cs;
      bool is_used;
      bool removes_parent_rows;

      Table output;
      std::vector<RowMap> child_row_maps;
    };

    explicit JoinHelper(base::FlatHashMap<const JoinTreeNode*, NodeState>*);
    void Build(JoinTreeNode* node);
    void ApplyRowMap(JoinTreeNode* node);

   private:
    void ApplyRowMap(JoinTreeNode* node, RowMap rm);

    base::FlatHashMap<const JoinTreeNode*, NodeState>* state_;
  };

  View(const char* name,
       std::unique_ptr<JoinTreeNode> root,
       std::vector<SourceColumn> source_col_by_output_idx,
       Table::Schema schema);

  template <typename Fn>
  void PostOrderDfs(JoinTreeNode* node, Fn fn) const {
    for (const auto& child : node->children) {
      PostOrderDfs(child.get(), fn);
    }
    fn(node);
  }

  const char* name_ = nullptr;
  std::unique_ptr<JoinTreeNode> join_tree_root_;
  std::vector<SourceColumn> source_col_by_output_idx_;
  Table::Schema schema_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_VIEW_H_
