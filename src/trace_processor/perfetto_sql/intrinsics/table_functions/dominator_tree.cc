/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/dominator_tree.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"
#include "src/trace_processor/sqlite/query_constraints.h"
#include "src/trace_processor/sqlite/sqlite_utils.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {
namespace tables {
DominatorTreeTable::~DominatorTreeTable() = default;
}  // namespace tables

namespace {

constexpr int kInTableName =
    static_cast<int>(tables::DominatorTreeTable::ColumnIndex::in_table_name);
constexpr int kInRootNodeId =
    static_cast<int>(tables::DominatorTreeTable::ColumnIndex::in_root_node_id);

// Represents a node in the graph which the dominator tree is being computed on.
struct Node {
  uint32_t id;
  bool operator==(const Node& v) const { return id == v.id; }
};

// Represents the "number" (i.e. index) of a node in the spanning tree computed
// by a DFS on the graph.
struct TreeNumber {
  uint32_t i;
  bool operator<(const TreeNumber& o) const { return i < o.i; }
};

class Forest;

// Helper class which contains the "global state" used by the Lengauer-Tarjan
// algorithm.
class Graph {
 public:
  static base::StatusOr<Graph> Create(const ColumnLegacy& source_node_ids,
                                      const ColumnLegacy& dest_node_ids) {
    Graph graph;
    PERFETTO_CHECK(source_node_ids.overlay().size() ==
                   dest_node_ids.overlay().size());

    // TODO(lalitm): when we have CREATE PERFETTO INDEX available, remove this
    // and instead directly query the table to get this information.
    for (uint32_t i = 0; i < source_node_ids.overlay().size(); ++i) {
      SqlValue source_id = source_node_ids.Get(i);
      if (source_id.type != SqlValue::Type::kLong) {
        return base::ErrStatus("source_ids contains a non-integer value");
      }
      SqlValue dest_id = dest_node_ids.Get(i);
      if (dest_id.type != SqlValue::Type::kLong) {
        return base::ErrStatus("dest_ids contains a non-integer value");
      }
      graph.AddEdge(Node{static_cast<uint32_t>(source_id.AsLong())},
                    Node{static_cast<uint32_t>(dest_id.AsLong())});
    }
    return graph;
  }

  // Lengauer-Tarjan Dominators: Step 1.
  void RunDfs(Node root_node) { Dfs(root_node, std::nullopt); }

  // Lengauer-Tarjan Dominators: Step 2 and 3.
  void ComputeSemiDominatorAndPartialDominator(Forest&);

  // Lengauer-Tarjan Dominators: Step 4.
  void ComputeDominators();

  // Converts the dominator tree to a table.
  std::unique_ptr<Table> ToTable(StringPool* pool,
                                 StringPool::Id table_name_id,
                                 Node root_node) && {
    auto table = std::make_unique<tables::DominatorTreeTable>(pool);
    tables::DominatorTreeTable::Row r;
    r.in_table_name = table_name_id;
    r.in_root_node_id = root_node.id;
    for (uint32_t i = 0; i < node_count_in_tree(); ++i) {
      Node v = GetNodeForTreeNumber(TreeNumber{i});
      NodeState& v_state = GetStateForNode(v);
      r.node_id = v.id;
      r.dominator_node_id = v == root_node
                                ? std::nullopt
                                : std::make_optional(v_state.dominator.id);
      table->Insert(r);
    }
    return std::move(table);
  }

  // Returns the TreeNumber for a given Node.
  TreeNumber GetSemiDominator(Node v) const {
    return GetStateForNode(v).semi_dominator;
  }

  // Returns the number of nodes in the tree (== the number of nodes in
  // the graph.)
  uint32_t node_count_in_tree() const {
    return static_cast<uint32_t>(node_by_tree_number_.size());
  }
  // Returns the "range" of the ids of the range (i.e. max(node id) + 1).
  //
  // This is useful for creating vectors which are indexed by node id.
  uint32_t node_id_range() const {
    return static_cast<uint32_t>(state_by_node_.size());
  }

 private:
  // Struct containing the state needed for each node.
  struct NodeState {
    std::vector<Node> successors;
    std::vector<Node> predecessors;
    std::optional<TreeNumber> tree_parent;
    std::vector<Node> self_as_semi_dominator;
    TreeNumber semi_dominator{0};
    Node dominator{0};
  };

  void AddEdge(Node source, Node dest) {
    state_by_node_.resize(std::max<size_t>(
        state_by_node_.size(), std::max(source.id + 1, dest.id + 1)));
    GetStateForNode(source).successors.push_back(dest);
    GetStateForNode(dest).predecessors.push_back(source);
  }

  void Dfs(Node v, std::optional<TreeNumber> parent);

  const NodeState& GetStateForNode(Node v) const {
    return state_by_node_[v.id];
  }
  NodeState& GetStateForNode(Node v) { return state_by_node_[v.id]; }
  Node& GetNodeForTreeNumber(TreeNumber d) { return node_by_tree_number_[d.i]; }

  std::vector<NodeState> state_by_node_;
  std::vector<Node> node_by_tree_number_;
};

// Implementation of the "union-find" like helper data structure used by the
// Lengauer-Tarjan algorithm.
//
// This corresponds to the "Link" and "Eval" functions in the paper.
class Forest {
 public:
  explicit Forest(uint32_t vertices_count) : state_by_node_(vertices_count) {
    for (uint32_t i = 0; i < vertices_count; ++i) {
      state_by_node_[i].min_semi_dominator_until_ancestor = Node{i};
    }
  }

  // Corresponds to the "Link" function in the paper.
  void Link(Node ancestor, Node descendant) {
    std::optional<Node>& a = state_by_node_[descendant.id].ancestor;
    PERFETTO_DCHECK(!a);
    a = ancestor;
  }

  // Corresponds to the "Eval" function in the paper.
  Node GetMinSemiDominatorToAncestor(Node vertex, const Graph& graph) {
    State& state = GetStateForNode(vertex);
    if (!state.ancestor) {
      return vertex;
    }
    Compress(vertex, graph);
    return state.min_semi_dominator_until_ancestor;
  }

 private:
  struct State {
    std::optional<Node> ancestor;
    Node min_semi_dominator_until_ancestor;
  };

  // Implements the O(log(n)) path-compression algorithm in the paper.
  void Compress(Node vertex, const Graph& graph) {
    State& state = GetStateForNode(vertex);
    PERFETTO_CHECK(state.ancestor);
    State& ancestor_state = state_by_node_[state.ancestor->id];
    if (auto grand_ancestor = ancestor_state.ancestor; !grand_ancestor) {
      return;
    }
    Compress(*state.ancestor, graph);

    Node ancestor_min = ancestor_state.min_semi_dominator_until_ancestor;
    Node self_min = state.min_semi_dominator_until_ancestor;
    if (graph.GetSemiDominator(ancestor_min) <
        graph.GetSemiDominator(self_min)) {
      state.min_semi_dominator_until_ancestor = ancestor_min;
    }
    state.ancestor = ancestor_state.ancestor;
  }

  State& GetStateForNode(Node v) { return state_by_node_[v.id]; }

  std::vector<State> state_by_node_;
};

// Lengauer-Tarjan Dominators: Step 1.
void Graph::Dfs(Node v, std::optional<TreeNumber> parent) {
  NodeState& state = GetStateForNode(v);
  if (state.tree_parent) {
    return;
  }

  TreeNumber tree_number{static_cast<uint32_t>(node_by_tree_number_.size())};
  state.tree_parent = parent;
  state.semi_dominator = tree_number;
  node_by_tree_number_.push_back(v);

  for (Node c : state.successors) {
    Dfs(c, tree_number);
  }
}

// Lengauer-Tarjan Dominators: Step 2 & 3.
void Graph::ComputeSemiDominatorAndPartialDominator(Forest& forest) {
  // Note the >0 is *intentional* as we do *not* want to process the root.
  for (uint32_t i = node_count_in_tree() - 1; i > 0; --i) {
    Node w = GetNodeForTreeNumber(TreeNumber{i});
    NodeState& w_state = GetStateForNode(w);
    for (Node v : w_state.predecessors) {
      Node u = forest.GetMinSemiDominatorToAncestor(v, *this);
      w_state.semi_dominator =
          std::min(w_state.semi_dominator, GetStateForNode(u).semi_dominator);
    }
    NodeState& semi_dominator_state =
        GetStateForNode(GetNodeForTreeNumber(w_state.semi_dominator));
    semi_dominator_state.self_as_semi_dominator.push_back(w);
    PERFETTO_CHECK(w_state.tree_parent);

    Node w_parent = GetNodeForTreeNumber(*w_state.tree_parent);
    forest.Link(w_parent, w);

    NodeState& w_parent_state = GetStateForNode(w_parent);
    for (Node v : w_parent_state.self_as_semi_dominator) {
      NodeState& v_state = GetStateForNode(v);

      Node u = forest.GetMinSemiDominatorToAncestor(v, *this);
      NodeState& u_state = GetStateForNode(u);

      u_state.dominator =
          u_state.semi_dominator < v_state.semi_dominator ? u : w_parent;
    }
    w_parent_state.self_as_semi_dominator.clear();
  }
}

// Lengauer-Tarjan Dominators: Step 4.
void Graph::ComputeDominators() {
  // Starting from 1 is intentional as we don't want to process the root node.
  for (uint32_t i = 1; i < node_count_in_tree(); ++i) {
    Node w = GetNodeForTreeNumber(TreeNumber{i});
    NodeState& w_state = GetStateForNode(w);
    Node semi_dominator = GetNodeForTreeNumber(w_state.semi_dominator);
    if (w_state.dominator == semi_dominator) {
      continue;
    }
    w_state.dominator = GetStateForNode(w_state.dominator).dominator;
  }
}

}  // namespace

DominatorTree::DominatorTree(StringPool* pool, const PerfettoSqlEngine& engine)
    : pool_(pool), engine_(&engine) {}
DominatorTree::~DominatorTree() = default;

Table::Schema DominatorTree::CreateSchema() {
  return tables::DominatorTreeTable::ComputeStaticSchema();
}

std::string DominatorTree::TableName() {
  return tables::DominatorTreeTable::Name();
}

uint32_t DominatorTree::EstimateRowCount() {
  // TODO(lalitm): improve this estimate.
  return 1024;
}

base::Status DominatorTree::ValidateConstraints(const QueryConstraints& qc) {
  const auto& cs = qc.constraints();

  auto id_fn = [](const QueryConstraints::Constraint& c) {
    return c.column == kInTableName && sqlite_utils::IsOpEq(c.op);
  };
  bool has_id_cs = std::find_if(cs.begin(), cs.end(), id_fn) != cs.end();

  auto root_fn = [](const QueryConstraints::Constraint& c) {
    return c.column == kInRootNodeId && sqlite_utils::IsOpEq(c.op);
  };
  bool has_root_cs = std::find_if(cs.begin(), cs.end(), root_fn) != cs.end();

  return has_id_cs && has_root_cs
             ? base::OkStatus()
             : base::ErrStatus("Failed to find required constraints");
}

base::Status DominatorTree::ComputeTable(const std::vector<Constraint>& cs,
                                         const std::vector<Order>&,
                                         const BitVector&,
                                         std::unique_ptr<Table>& table_return) {
  auto name_it = std::find_if(cs.begin(), cs.end(), [](const Constraint& c) {
    return c.col_idx == kInTableName && c.op == FilterOp::kEq;
  });
  if (name_it == cs.end()) {
    return base::ErrStatus("no table name specified.");
  }
  if (name_it->value.type != SqlValue::Type::kString) {
    return base::ErrStatus("table name should be a string.");
  }
  auto root_id_it = std::find_if(cs.begin(), cs.end(), [](const Constraint& c) {
    return c.col_idx == kInRootNodeId && c.op == FilterOp::kEq;
  });
  if (root_id_it == cs.end()) {
    return base::ErrStatus("no root node specified.");
  }
  if (root_id_it->value.type != SqlValue::Type::kLong) {
    return base::ErrStatus("root node should be a int.");
  }

  const Table* table =
      engine_->GetRuntimeTableOrNull(name_it->value.AsString());
  if (!table) {
    table = engine_->GetStaticTableOrNull(name_it->value.AsString());
  }
  if (!table) {
    return base::ErrStatus("Unable to find table %s",
                           name_it->value.AsString());
  }
  const ColumnLegacy* source_node_ids =
      table->GetColumnByName("source_node_id");
  if (!source_node_ids) {
    return base::ErrStatus("Table %s is missing 'source_node_id' column",
                           name_it->value.AsString());
  }

  const ColumnLegacy* dest_node_ids = table->GetColumnByName("dest_node_id");
  if (!dest_node_ids) {
    return base::ErrStatus("Table %s is missing 'dest_node_id' column",
                           name_it->value.AsString());
  }

  Node root_node{static_cast<uint32_t>(root_id_it->value.AsLong())};
  base::StatusOr<Graph> graph = Graph::Create(*source_node_ids, *dest_node_ids);
  RETURN_IF_ERROR(graph.status());
  Forest forest(graph->node_id_range());

  // Execute the Lengauer-Tarjan Dominators algorithm to compute the dominator
  // tree.
  graph->RunDfs(root_node);
  graph->ComputeSemiDominatorAndPartialDominator(forest);
  graph->ComputeDominators();

  // Take the computed dominator tree and convert it to a table.
  StringPool::Id table_name_id = pool_->InternString(name_it->value.AsString());
  table_return = std::move(*graph).ToTable(pool_, table_name_id, root_node);

  return base::OkStatus();
}

}  // namespace perfetto::trace_processor
