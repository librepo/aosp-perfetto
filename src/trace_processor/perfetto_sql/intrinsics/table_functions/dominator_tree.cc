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

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "perfetto/base/status.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/table.h"
#include "src/trace_processor/db/typed_column.h"
#include "src/trace_processor/perfetto_sql/engine/perfetto_sql_engine.h"
#include "src/trace_processor/perfetto_sql/intrinsics/table_functions/tables_py.h"

namespace perfetto {
namespace trace_processor {
namespace tables {
DominatorTreeTable::~DominatorTreeTable() = default;
}  // namespace tables

namespace {
constexpr int kGraphTableNameColIndex =
    static_cast<int>(tables::DominatorTreeTable::ColumnIndex::graph_table_name);

struct Vertex {
  uint32_t i;

  bool operator==(const Vertex& v) const { return i == v.i; }
  bool operator!=(const Vertex& v) const { return !(*this == v); }
  Vertex& operator++() {
    ++i;
    return *this;
  }
};

struct DfsNumber {
  uint32_t i;

  bool operator<(const DfsNumber& o) const { return i < o.i; }
  bool operator!=(const DfsNumber& d) const { return i != d.i; }

  DfsNumber& operator++() {
    ++i;
    return *this;
  }
  DfsNumber& operator--() {
    --i;
    return *this;
  }
};

class Forest;

class Graph {
 public:
  Graph(const Table& table,
        const TypedColumn<int64_t>& source_ids,
        const TypedColumn<int64_t>& dest_ids) {
    // TODO(lalitm): when we have CREATE PERFETTO INDEX available, remove this
    // and instead directly query the table to get this information.
    for (uint32_t i = 0; i < table.row_count(); ++i) {
      // TODO(lalitm): check and return an error if out of bounds.
      AddEdge(Vertex{static_cast<uint32_t>(source_ids[i])},
              Vertex{static_cast<uint32_t>(dest_ids[i])});
    }

    // Add the superroot node.
    state_by_vertex_.emplace_back();

    // Add the two-way links between the superroot and the roots.
    Vertex superoot = GetSuperrootVertex();
    VertexState& superroot_state = GetStateForVertex(superoot);
    for (Vertex v = vertices_begin(); v != vertices_end_excluding_superroot();
         ++v) {
      VertexState& state = GetStateForVertex(v);
      if (!state.predecessors.empty()) {
        continue;
      }
      if (state.successors.empty()) {
        continue;
      }
      superroot_state.successors.push_back(v);
      state.predecessors.push_back(superoot);
    }
  }

  // Lengauer-Tarjan Dominators: Step 1.
  void RunDfs() { Dfs(GetSuperrootVertex(), std::nullopt); }

  // Lengauer-Tarjan Dominators: Step 2 and 3.
  void ComputeSemiDominatorAndPartialDominator(Forest&);

  // Lengauer-Tarjan Dominators: Step 4.
  void ComputeDominators() {
    for (DfsNumber d = dfs_number_begin_excluding_superroot();
         d < dfs_number_end(); ++d) {
      Vertex w = GetVertexForDfsNumber(d);
      VertexState& w_state = GetStateForVertex(w);
      Vertex semi_dominator = GetVertexForDfsNumber(w_state.semi_dominator);
      if (w_state.dominator == semi_dominator) {
        continue;
      }
      w_state.dominator = GetStateForVertex(w_state.dominator).dominator;
    }
  }

  std::unique_ptr<Table> ToTable(StringPool* pool,
                                 StringPool::Id table_name_id) && {
    Vertex superoot = GetSuperrootVertex();
    auto table = std::make_unique<tables::DominatorTreeTable>(pool);
    tables::DominatorTreeTable::Row r;
    r.graph_table_name = table_name_id;
    for (Vertex v = vertices_begin(); v != vertices_end_excluding_superroot();
         ++v) {
      VertexState& v_state = GetStateForVertex(v);
      if (!v_state.dfs_parent) {
        continue;
      }
      r.graph_table_id = v.i;
      r.graph_table_parent_id = v_state.dominator == superoot
                                    ? std::nullopt
                                    : std::make_optional(v_state.dominator.i);
      table->Insert(r);
    }
    return std::move(table);
  }

  DfsNumber GetSemiDominator(Vertex v) const {
    return GetStateForVertex(v).semi_dominator;
  }

  uint32_t vertices_count() const {
    return static_cast<uint32_t>(state_by_vertex_.size());
  }

 private:
  struct VertexState {
    std::vector<Vertex> successors;
    std::vector<Vertex> predecessors;
    std::optional<Vertex> dfs_parent;
    std::vector<Vertex> self_as_semi_dominator;
    DfsNumber semi_dominator{0};
    Vertex dominator{0};
  };

  void AddEdge(Vertex source, Vertex dest) {
    state_by_vertex_.resize(std::max<size_t>(
        state_by_vertex_.size(), std::max(source.i + 1, dest.i + 1)));
    GetStateForVertex(source).successors.push_back(dest);
    GetStateForVertex(dest).predecessors.push_back(source);
  }

  void Dfs(Vertex v, std::optional<Vertex> parent) {
    VertexState& state = GetStateForVertex(v);
    if (state.dfs_parent) {
      return;
    }
    state.dfs_parent = parent;
    state.semi_dominator =
        DfsNumber{static_cast<uint32_t>(vertex_by_dfs_number_.size())};
    vertex_by_dfs_number_.push_back(v);

    for (Vertex c : state.successors) {
      Dfs(c, v);
    }
  }

  Vertex GetSuperrootVertex() { return Vertex{vertices_count() - 1}; }

  const VertexState& GetStateForVertex(Vertex v) const {
    return state_by_vertex_[v.i];
  }
  VertexState& GetStateForVertex(Vertex v) { return state_by_vertex_[v.i]; }
  Vertex& GetVertexForDfsNumber(DfsNumber d) {
    return vertex_by_dfs_number_[d.i];
  }

  Vertex vertices_begin() const { return Vertex{0}; }
  Vertex vertices_end_excluding_superroot() const {
    return Vertex{vertices_count() - 1};
  }
  DfsNumber dfs_number_begin_excluding_superroot() const {
    return DfsNumber{1};
  }
  DfsNumber dfs_number_end() const {
    return DfsNumber{static_cast<uint32_t>(vertex_by_dfs_number_.size())};
  }

  std::vector<VertexState> state_by_vertex_;
  std::vector<Vertex> vertex_by_dfs_number_;
};

class Forest {
 public:
  explicit Forest(uint32_t vertices_count) : state_by_vertex_(vertices_count) {
    for (uint32_t i = 0; i < vertices_count; ++i) {
      state_by_vertex_[i].min_semi_dominator_until_ancestor = Vertex{i};
    }
  }

  void Link(Vertex ancestor, Vertex descendant) {
    std::optional<Vertex>& a = state_by_vertex_[descendant.i].ancestor;
    PERFETTO_DCHECK(!a);
    a = ancestor;
  }

  Vertex GetMinSemiDominatorToAncestor(Vertex vertex, const Graph& graph) {
    State& state = GetStateForVertex(vertex);
    if (!state.ancestor) {
      return vertex;
    }
    Compress(vertex, graph);
    return state.min_semi_dominator_until_ancestor;
  }

 private:
  struct State {
    std::optional<Vertex> ancestor;
    Vertex min_semi_dominator_until_ancestor;
  };

  void Compress(Vertex vertex, const Graph& graph) {
    State& state = GetStateForVertex(vertex);
    PERFETTO_CHECK(state.ancestor);
    State& ancestor_state = state_by_vertex_[state.ancestor->i];
    if (auto grand_ancestor = ancestor_state.ancestor; !grand_ancestor) {
      return;
    }
    Compress(*state.ancestor, graph);

    Vertex ancestor_min = ancestor_state.min_semi_dominator_until_ancestor;
    Vertex self_min = state.min_semi_dominator_until_ancestor;
    if (graph.GetSemiDominator(ancestor_min) <
        graph.GetSemiDominator(self_min)) {
      state.min_semi_dominator_until_ancestor = ancestor_min;
    }
    state.ancestor = ancestor_state.ancestor;
  }

  State& GetStateForVertex(Vertex v) { return state_by_vertex_[v.i]; }

  std::vector<State> state_by_vertex_;
};

void Graph::ComputeSemiDominatorAndPartialDominator(Forest& forest) {
  // Note the >0 is *intentional* as we do *not* want to process the superroot.
  for (DfsNumber d = --dfs_number_end();
       d != dfs_number_begin_excluding_superroot(); --d) {
    Vertex w = GetVertexForDfsNumber(d);
    VertexState& w_state = GetStateForVertex(w);
    for (Vertex v : w_state.predecessors) {
      Vertex u = forest.GetMinSemiDominatorToAncestor(v, *this);
      w_state.semi_dominator =
          std::min(w_state.semi_dominator, GetStateForVertex(u).semi_dominator);
    }
    VertexState& semi_dominator_state =
        GetStateForVertex(GetVertexForDfsNumber(w_state.semi_dominator));
    semi_dominator_state.self_as_semi_dominator.push_back(w);
    PERFETTO_CHECK(w_state.dfs_parent);

    Vertex w_parent = *w_state.dfs_parent;
    forest.Link(w_parent, w);

    VertexState& w_parent_state = GetStateForVertex(w_parent);
    for (Vertex v : w_parent_state.self_as_semi_dominator) {
      VertexState& v_state = GetStateForVertex(v);

      Vertex u = forest.GetMinSemiDominatorToAncestor(v, *this);
      VertexState& u_state = GetStateForVertex(u);

      u_state.dominator =
          u_state.semi_dominator < v_state.semi_dominator ? u : w_parent;
    }
    w_parent_state.self_as_semi_dominator.clear();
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
    return c.column == kGraphTableNameColIndex && sqlite_utils::IsOpEq(c.op);
  };
  bool has_id_cs = std::find_if(cs.begin(), cs.end(), id_fn) != cs.end();
  return has_id_cs ? base::OkStatus()
                   : base::ErrStatus("Failed to find required constraints");
}

base::Status DominatorTree::ComputeTable(const std::vector<Constraint>& cs,
                                         const std::vector<Order>&,
                                         const BitVector&,
                                         std::unique_ptr<Table>& table_return) {
  auto constraint_it =
      std::find_if(cs.begin(), cs.end(), [](const Constraint& c) {
        return c.col_idx == kGraphTableNameColIndex && c.op == FilterOp::kEq;
      });
  if (constraint_it == cs.end()) {
    return base::ErrStatus("no start id specified.");
  }
  if (constraint_it->value.type != SqlValue::Type::kString) {
    return base::ErrStatus("start id should be a string.");
  }

  const Table* table =
      engine_->GetRuntimeTableOrNull(constraint_it->value.AsString());
  if (!table) {
    table = engine_->GetStaticTableOrNull(constraint_it->value.AsString());
  }
  if (!table) {
    return base::ErrStatus("Unable to find table %s",
                           constraint_it->value.AsString());
  }
  if (!table->GetColumnByName("source_id")) {
    return base::ErrStatus("Table %s is missing 'source_id' column",
                           constraint_it->value.AsString());
  }
  if (!table->GetColumnByName("dest_id")) {
    return base::ErrStatus("Table %s is missing 'dest_id' column",
                           constraint_it->value.AsString());
  }

  const TypedColumn<int64_t>& source_ids =
      table->GetTypedColumnByName<int64_t>("source_id");
  const TypedColumn<int64_t>& dest_ids =
      table->GetTypedColumnByName<int64_t>("dest_id");

  Graph graph(*table, source_ids, dest_ids);
  Forest forest(graph.vertices_count());

  // Execute the Lengauer-Tarjan Dominators algorithm to compute the dominator
  // tree.
  graph.RunDfs();
  graph.ComputeSemiDominatorAndPartialDominator(forest);
  graph.ComputeDominators();

  // Take the computed dominator tree and convert it to a table.
  StringPool::Id table_name_id =
      pool_->InternString(constraint_it->value.AsString());
  table_return = std::move(graph).ToTable(pool_, table_name_id);

  return base::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
