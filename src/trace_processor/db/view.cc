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

#include "src/trace_processor/db/view.h"

#include <stddef.h>
#include <stdint.h>
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/flat_set.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/db/typed_column.h"

namespace perfetto {
namespace trace_processor {

View::View() = default;

View::View(const char* name,
           std::unique_ptr<JoinTreeNode> root,
           std::vector<SourceColumn> source_col_by_output_idx,
           Table::Schema schema)
    : name_(name),
      join_tree_root_(std::move(root)),
      source_col_by_output_idx_(std::move(source_col_by_output_idx)),
      schema_(std::move(schema)) {}

View::~View() = default;

base::Status View::Create(const char* name,
                          Table* root_table,
                          const char* root_table_name,
                          std::vector<Join> joins,
                          std::vector<OutputColumn> cols,
                          View* view) {
  // Insert the node for the root table; the column indices being nullopt
  // indicates this is the root.
  std::unique_ptr<JoinTreeNode> root_node(
      new JoinTreeNode{root_table, base::nullopt, base::nullopt,
                       JoinFlag::kNoFlag, JoinTreeNode::Children{}});
  base::FlatHashMap<base::StringView, JoinTreeNode*> node_map;
  node_map.Insert(root_table_name, root_node.get());

  // Verify that all the joins are well-formed and build the join-tree
  // structure.
  for (const auto& join : joins) {
    // Verify that the previous table was previously defined (either by
    // the root or prior join).
    auto* prev_node_it = node_map.Find(join.prev_table_name);
    if (!prev_node_it) {
      return base::ErrStatus(
          "View %s has table %s joining with table %s which was not "
          "previously "
          "defined",
          name, join.table_name, join.prev_table_name);
    }
    auto* prev_node = *prev_node_it;

    // Verify that the previous table's column exists.
    base::Optional<uint32_t> opt_prev_col_idx =
        prev_node->table->GetColumnIndexByName(join.prev_col);
    if (!opt_prev_col_idx) {
      return base::ErrStatus(
          "View %s references column %s in table %s which does not exist", name,
          join.prev_col, join.prev_table_name);
    }

    // Verify that the current table's column exists.
    base::Optional<uint32_t> opt_col_idx =
        join.table->GetColumnIndexByName(join.col);
    if (!opt_col_idx) {
      return base::ErrStatus(
          "View %s references column %s in table %s which does not exist", name,
          join.col, join.table_name);
    }

    // TODO(lalitm): add some extra checks about the columns being joined here
    // (i.e. right column being an id, left column being non-nullable, neither
    // column being a dummy column etc, neither column is hidden etc.).

    // Build the node and insert it into the map.
    prev_node->children.emplace_back(
        new JoinTreeNode{join.table, *opt_col_idx, *opt_prev_col_idx,
                         join.join_flags, JoinTreeNode::Children{}});

    auto it_and_inserted =
        node_map.Insert(join.table_name, prev_node->children.back().get());
    if (!it_and_inserted.second) {
      return base::ErrStatus("View %s has duplicate table name %s", name,
                             join.table_name);
    }
  }

  // Verify that there all the output columns are well formed.
  {
    base::FlatSet<base::StringView> col_names;
    for (const auto& col : cols) {
      auto it_and_inserted = col_names.insert(col.col_name);
      if (!it_and_inserted.second) {
        return base::ErrStatus("View %s has duplicate column %s", name,
                               col.col_name);
      }

      const auto* node_it = node_map.Find(col.source_table_name);
      if (!node_it) {
        return base::ErrStatus(
            "View %s references table %s as source for column %s which does "
            "not exist",
            name, col.source_table_name, col.col_name);
      }

      const auto* node = *node_it;
      if (!node->table->GetColumnIndexByName(col.source_col_name)) {
        return base::ErrStatus(
            "View %s references column %s in table %s as source for column %s "
            "which does not exist",
            name, col.source_col_name, col.source_table_name, col.col_name);
      }
    }
  }

  // Build the schema of the output table and a mapping from each output column
  // to the source column which generates it.
  std::vector<SourceColumn> source_col_by_output_idx(cols.size());
  Table::Schema schema;
  for (const auto& col : cols) {
    const auto* node = *node_map.Find(col.source_table_name);
    uint32_t table_col_idx =
        *node->table->GetColumnIndexByName(col.source_col_name);

    const auto& table_col = node->table->GetColumn(table_col_idx);
    PERFETTO_DCHECK(!table_col.IsHidden());

    base::StringView source_table_name(col.source_table_name);
    schema.columns.emplace_back(Table::Schema::Column{
        col.col_name, table_col.type(),
        source_table_name == root_table_name ? table_col.IsId() : false,
        source_table_name == root_table_name ? table_col.IsSorted() : false,
        table_col.IsHidden()});

    uint32_t output_idx = static_cast<uint32_t>(schema.columns.size() - 1);
    source_col_by_output_idx[output_idx] = {node, table_col_idx};
  }

  *view = View(name, std::move(root_node), std::move(source_col_by_output_idx),
               std::move(schema));
  return base::OkStatus();
}

View::View(const char* name,
           Table* root_table,
           const char* root_table_name,
           std::vector<Join> joins,
           std::vector<OutputColumn> columns) {
  base::Status status = Create(name, root_table, root_table_name,
                               std::move(joins), std::move(columns), this);
  if (!status.ok()) {
    PERFETTO_FATAL("Failed building view: %s", status.c_message());
  }
}

Table View::Query(const std::vector<Constraint>& cs,
                  const std::vector<Order>& ob,
                  const BitVector& cols_used) const {
  // Populate the map contains all the nodes in the tree.
  base::FlatHashMap<const JoinTreeNode*, JoinHelper::NodeState> node_state;
  PostOrderDfs(join_tree_root_.get(), [&node_state](JoinTreeNode* node) {
    node_state.Insert(node, JoinHelper::NodeState{{}, false, false, {}, {}});
  });

  // For each constraint, add the translated constraint to the relevant table's
  // constraint set.
  for (const auto& c : cs) {
    const auto& source_col = source_col_by_output_idx_[c.col_idx];
    auto& metadata = *node_state.Find(source_col.node);
    metadata.cs.emplace_back(
        Constraint{source_col.source_col_idx, c.op, c.value});
  }

  // For each used column, mark the associated table as being used.
  for (auto it = cols_used.IterateSetBits(); it; it.Next()) {
    const auto& source = source_col_by_output_idx_[it.index()];
    node_state.Find(source.node)->is_used = true;
  }

  // For each node, figure out whether ti will cause parent rows
  // to be removed.
  for (auto it = node_state.GetIterator(); it; ++it) {
    // The below logic doesn't make sense on the root node.
    if (it.key() == join_tree_root_.get())
      continue;

    // A join will retain (i.e. *not* remove parent rows) if one of the
    // following is true:
    //  a) the child (right-side of join) table contains every id
    //     which could exist in the parent (left-side) table.
    // TODO(lalitm): add more conditions here.
    bool join_retains_parent_rows =
        (it.key()->join_flags & JoinFlag::kIdAlwaysPresent) != 0;

    // However, if this table has constraints, then we could always remove the
    // parents rows even if the join would normally retain all rows.
    it.value().removes_parent_rows =
        !it.value().cs.empty() || !join_retains_parent_rows;
  }

  // Do a DFS on the node tree and propogate up the is_used and
  // removes_parent_rows boolean. In other words, if a table is used by SQLite,
  // every ancestor must also be used as we need to join with every table on the
  // path between the root and used table. Similarily, if a table removes parent
  // rows, then it does this recursively upwards.
  PostOrderDfs(join_tree_root_.get(), [&node_state](JoinTreeNode* node) {
    auto& metadata = *node_state.Find(node);
    for (const auto& child : node->children) {
      const auto& child_metadata = *node_state.Find(child.get());
      metadata.is_used |= child_metadata.is_used;
      metadata.removes_parent_rows |= child_metadata.removes_parent_rows;
    }
  });

  // The "meat" of the algorithm: here, we actually compute the tables and
  // RowMaps recursively. We then apply the computed RowMaps recursively also.
  JoinHelper helper(&node_state);
  helper.Build(join_tree_root_.get());
  helper.ApplyRowMap(join_tree_root_.get());

  Table output;
  output.row_count_ =
      node_state.Find(join_tree_root_.get())->output.row_count();
  output.row_maps_.emplace_back(RowMap(0, output.row_count_));

  struct RowMapLocatorKey {
    const JoinTreeNode* node;
    uint32_t rm_index;
    bool operator==(const RowMapLocatorKey& key) const {
      return node == key.node && rm_index == key.rm_index;
    }
  };
  struct LocatorHasher {
    uint64_t operator()(const RowMapLocatorKey& key) {
      base::Hash hash;
      hash.Update(reinterpret_cast<int64_t>(key.node));
      hash.Update(key.rm_index);
      return hash.digest();
    }
  };
  base::FlatHashMap<RowMapLocatorKey, uint32_t, LocatorHasher> cached_rm;
  for (auto it = cols_used.IterateAllBits(); it; it.Next()) {
    const char* col_name = schema_.columns[it.index()].name.c_str();
    if (!it.IsSet()) {
      output.columns_.emplace_back(
          Column::DummyColumn(col_name, &output, it.index()));
      continue;
    }

    const auto& source_col = source_col_by_output_idx_[it.index()];

    auto& node_table = node_state.Find(source_col.node)->output;
    const auto& table_col = node_table.GetColumn(source_col.source_col_idx);

    RowMapLocatorKey rm_key{source_col.node, table_col.row_map_idx_};
    auto* cached_rm_idx = cached_rm.Find(rm_key);
    uint32_t rm_idx;
    if (cached_rm_idx == nullptr) {
      rm_idx = static_cast<uint32_t>(output.row_maps_.size());
      cached_rm.Insert(rm_key, rm_idx);
      output.row_maps_.emplace_back(
          std::move(node_table.row_maps_[table_col.row_map_idx_]));
    } else {
      rm_idx = *cached_rm_idx;
    }

    output.columns_.emplace_back(
        Column(table_col, &output, it.index(), rm_idx, col_name));
  }
  return output.Sort(ob);
}

View::JoinHelper::JoinHelper(
    base::FlatHashMap<const JoinTreeNode*, NodeState>* state)
    : state_(state) {}

void View::JoinHelper::Build(JoinTreeNode* node) {
  const auto& state = state_->Find(node);

  // TODO(lalitm): instead of building a table directly, we could instead
  // build a RowMap and lazily apply the RowMap to the row maps in the
  // table. While this would make this function marginally more efficient it
  // also makes code a lot more complicated so we haven't implemented this
  // for now. Revisit this in the future if this ends up being a bottleneck.

  // TODO(lalitm): instead of computing the left table straight away here, we
  // could more intelligently figure out whether doing the join first is more
  // efficient. Add this as an optimization in a follow-up CL.
  state->output = node->table->Filter(state->cs);

  for (const auto& child : node->children) {
    const auto& child_state = state_->Find(child.get());
    if (!child_state->is_used && !child_state->removes_parent_rows) {
      state->child_row_maps.emplace_back(RowMap(0, child->table->row_count()));
      continue;
    }

    Build(child.get());

    // Algorithm when child_metadata->removes_parent_rows:
    // 1. Recurse into right; we do this because we generally expect the
    //    right table to have << rows than the left table so the more we
    //    filter, the more rows we'll cut.
    // 2. Based on the number of entries in the right table, decide whether
    //    to filter then join or join then filter.

    // Algorithm when !child_metdata->removes_parent_rows:
    // 1. Filter the left; we don't bother with the right because we know
    //    that we'll never remove rows so all we need to do is join.
    // 2. Compute the join rowmap and store it.

    // The key to everything: store the computed table for the left hand side
    // AND the rowmap for the right hand side. Do the recursive rowmap
    // propogation in another pass once we're finished computing all the tables.

    const Column& left_col =
        state->output.GetColumn(*child->parent_join_col_idx);
    PERFETTO_CHECK(!left_col.IsDummy());
    PERFETTO_CHECK(!left_col.IsNullable());

    const Column& right_col =
        child_state->output.GetColumn(*child->join_col_idx);
    const auto& right_typed = *IdColumn<BaseId>::FromColumn(&right_col);

    RowMap left_idx_rm;
    std::vector<uint32_t> right_idx_vector;
    right_idx_vector.reserve(right_typed.row_map().size());

    const auto& left_typed = *TypedColumn<BaseId>::FromColumn(&left_col);
    if (right_typed.row_map().size() > 0) {
      std::vector<uint32_t> fhm(
          static_cast<size_t>(right_typed.Max()->AsLong()) + 1,
          std::numeric_limits<uint32_t>::max());

      for (auto it = right_typed.row_map().IterateRows(); it; it.Next()) {
        fhm[it.index()] = it.row();
      }

      left_idx_rm = RowMap(0, left_col.row_map().size());
      left_typed.row_map().FilterInto(&left_idx_rm, [&](uint32_t idx) {
        uint32_t row = left_typed.GetAtIdx(idx).value;
        if (row >= fhm.size())
          return false;

        uint32_t out_idx = fhm[row];
        if (out_idx == std::numeric_limits<uint32_t>::max())
          return false;
        right_idx_vector.emplace_back(out_idx);
        return true;
      });
    }
    state->output = state->output.Apply(std::move(left_idx_rm));
    state->child_row_maps.emplace_back(RowMap(std::move(right_idx_vector)));
  }
}

void View::JoinHelper::ApplyRowMap(JoinTreeNode* root) {
  const NodeState& state = *state_->Find(root);
  ApplyRowMap(root, RowMap(0, state.output.row_count()));
}

void View::JoinHelper::ApplyRowMap(JoinTreeNode* root, RowMap rm) {
  NodeState& state = *state_->Find(root);
  state.output = state.output.Apply(std::move(rm));

  PERFETTO_CHECK(root->children.size() == state.child_row_maps.size());
  for (uint32_t i = 0; i < root->children.size(); ++i) {
    ApplyRowMap(root->children[i].get(), std::move(state.child_row_maps[i]));
  }
}

uint32_t View::GetColumnCount() const {
  return static_cast<uint32_t>(schema_.columns.size());
}

uint32_t View::EstimateRowCount() const {
  uint32_t count = 0;
  PostOrderDfs(join_tree_root_.get(), [&count](JoinTreeNode* node) {
    count = std::max(node->table->row_count(), count);
  });
  return count;
}

}  // namespace trace_processor
}  // namespace perfetto
