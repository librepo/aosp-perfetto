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

CREATE PERFETTO MACRO critical_path(node_table TableOrSubQuery, edge_table TableOrSubQuery,
                                     root_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH
    nodes AS (
      SELECT node_id, prev_node_id, waker_node_id FROM $node_table
    ),
    edges AS (
      SELECT source_node_id, dest_node_id FROM $edge_table
    ),
    roots AS (
      SELECT root_node_id FROM $root_table
    ),
    root_bounds AS (
      SELECT MIN(root_node_id) AS min_root_node_id, MAX(root_node_id) AS max_root_node_id FROM roots
    ),
    search_bounds AS (
      SELECT COALESCE(prev_node_id, min_root_node_id) AS min_wakeup, max_root_node_id AS max_wakeup
      FROM root_bounds
      JOIN nodes
        ON node_id = min_root_node_id
    ) ,
    graph AS (
      SELECT
        source_node_id,
        IFNULL(dest_node_id, source_node_id) AS dest_node_id,
        source_node_id - IFNULL(dest_node_id, source_node_id) AS edge_weight
      FROM edges
      JOIN search_bounds
      WHERE source_node_id BETWEEN min_wakeup AND max_wakeup AND source_node_id IS NOT NULL
    ),
    root AS (
      SELECT
        root_node_id,
        node_id - COALESCE(prev_node_id, node_id) AS root_target_weight
      FROM roots
      JOIN nodes
        ON node_id = root_node_id
    )
  SELECT DISTINCT
    root_node_id AS root_id,
    root_node_id AS parent_id,
    node_id AS id
  FROM graph_reachable_weight_bounded_dfs !(graph, root, 1) cr
);

-- Flattens overlapping tasks within a critical path and flattens overlapping critical paths.
CREATE PERFETTO MACRO _critical_path_to_intervals(critical_path_table TableOrSubquery, node_table TableOrSubquery)
RETURNS TableOrSubquery
AS (
  WITH flat_tasks AS (
    SELECT
      node.ts,
      cr.root_id,
      cr.parent_id,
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
      cr.root_id,
      cr.parent_id
    FROM flat_tasks cr
    JOIN $node_table idle ON cr.root_id = idle.id
  )
  SELECT
    ts,
    MIN(cr_end_ts, idle_end_ts) - ts AS dur,
    id,
    root_id,
    parent_id
  FROM span_starts
  WHERE MIN(idle_end_ts, cr_end_ts) - ts > 0
);

-- Generates a flat critical path.
CREATE PERFETTO MACRO critical_path_intervals(node_table TableOrSubQuery, edge_table TableOrSubQuery,
                                     root_table TableOrSubQuery, interval_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH _critical_path_nodes AS (
    SELECT * FROM critical_path!($node_table, $edge_table, $root_table)
  ) SELECT root_id, parent_id, id, ts, dur
    FROM _critical_path_to_intervals !(_critical_path_nodes, $interval_table)
    UNION ALL
    SELECT cr.root_id, cr.parent_id, node.id, node.ts, node.dur
    FROM _critical_path_nodes cr
    JOIN $interval_table node ON parent_id = node.id
);
