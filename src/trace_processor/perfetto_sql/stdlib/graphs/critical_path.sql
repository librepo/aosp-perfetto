--
-- Copyright 2024 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the "License");
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an "AS IS" BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.
--

INCLUDE PERFETTO MODULE graphs.search;

-- Computes critical paths starting from a set of root nodes in a DAG.
-- This is useful for understanding the dependency graph of tasks. Every node represents a point in
-- time on some task where it transitioned from idle state to active state. The edge_table contains
-- directed edges from a node to the node that made it active defined as |source_node_id| to
-- |dest_node_id|.
-- The root_table contains the starting points of the critical_path computation. The root_table has
-- a root_node_id and prev_node_id column. prev_node_id is the point after which to stop the search.
-- The critical path output is a set of edges starting from a root and connecting every
-- reachable node from that root in the edges table.
-- Note that all ids must be unique and should be ordered in time such that if an event occurred
-- before another, the first event should have a lower id.
CREATE PERFETTO MACRO critical_path(edge_table TableOrSubQuery,
                                     root_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH
    _edges AS (
      SELECT source_node_id, dest_node_id FROM $edge_table
    ),
    _roots AS (
      SELECT
        root_node_id,
        COALESCE(prev_node_id, root_node_id) AS prev_node_id,
        (root_node_id - COALESCE(prev_node_id, root_node_id)) AS root_target_weight
      FROM $root_table
    ),
    _search_bounds AS (
      SELECT MIN(prev_node_id) AS min_wakeup, MAX(root_node_id) AS max_wakeup FROM _roots
    ),
    _graph AS (
      SELECT
        source_node_id,
        COALESCE(dest_node_id, source_node_id) AS dest_node_id,
        source_node_id - IFNULL(dest_node_id, source_node_id) AS edge_weight
      FROM _edges
      JOIN _search_bounds
      WHERE source_node_id BETWEEN min_wakeup AND max_wakeup AND source_node_id IS NOT NULL
    )
  SELECT DISTINCT
    root_node_id AS root_id,
    parent_node_id AS parent_id,
    node_id AS id
  FROM graph_reachable_weight_bounded_dfs !(_graph, _roots, 1) cr
);

-- Flattens overlapping tasks within a critical path and flattens overlapping critical paths.
CREATE PERFETTO MACRO _critical_path_to_intervals(critical_path_table TableOrSubquery, node_table TableOrSubquery)
RETURNS TableOrSubquery
AS (
  WITH flat_tasks AS (
    SELECT
      node.ts,
      cr.root_id,
      cr.id,
      LEAD(node.ts) OVER (PARTITION BY cr.root_id ORDER BY cr.id) - node.ts AS dur
    FROM $critical_path_table cr
    JOIN $node_table node USING(id)
  ), span_starts AS (
    SELECT
      MAX(cr.ts, idle.ts - idle_dur) AS ts,
      idle.ts AS idle_end_ts,
      cr.ts + cr.dur AS cr_end_ts,
      cr.id,
      cr.root_id
    FROM flat_tasks cr
    JOIN $node_table idle ON cr.root_id = idle.id
  )
  SELECT
    ts,
    MIN(cr_end_ts, idle_end_ts) - ts AS dur,
    id,
    root_id
  FROM span_starts
  WHERE MIN(idle_end_ts, cr_end_ts) - ts > 0
);

-- Generates a flat critical path.
CREATE PERFETTO MACRO critical_path_intervals(edge_table TableOrSubQuery,
                                     root_table TableOrSubQuery, interval_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH _critical_path_nodes AS (
    SELECT root_id, id FROM critical_path!($edge_table, $root_table)
  ) SELECT root_id, id, ts, dur
    FROM _critical_path_to_intervals !(_critical_path_nodes, $interval_table)
    UNION ALL
    SELECT node.id AS root_id, node.id, node.ts, node.dur
    FROM $interval_table node
    JOIN $root_table ON root_node_id = id
);
