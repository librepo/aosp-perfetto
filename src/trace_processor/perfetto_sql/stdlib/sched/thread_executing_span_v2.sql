--
-- Copyright 2023 The Android Open Source Project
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
INCLUDE PERFETTO MODULE sched.thread_executing_span;

--
-- Mapping from running thread state to runnable
CREATE or replace PERFETTO TABLE _waker_map
AS
WITH x AS (
SELECT id, waker_id, utid, state FROM thread_state WHERE state = 'Running' AND dur != -1
UNION ALL
SELECT id, waker_id, utid, state FROM _first_runnable_state
UNION ALL
SELECT id, waker_id, utid, state FROM _runnable_state
), y AS (
    SELECT
      id AS waker_id,
      state,
      max(id)
        filter(WHERE state = 'R')
          OVER (PARTITION BY utid ORDER BY id) AS id
    FROM x
  )
SELECT id, waker_id FROM y WHERE state = 'Running';

--
-- Builds the parent-child chain from all thread_executing_spans. The parent is the waker and
-- child is the wakee.
--
-- Note that this doesn't include the roots. We'll compute the roots below.
-- This two step process improves performance because it's more efficient to scan
-- parent and find a child between than to scan child and find the parent it lies between.
CREATE or replace PERFETTO TABLE _wakeup_chain
AS
SELECT
  _waker_map.id AS parent_id,
  prev_id,
  prev_end_ts,
  _wakeup.id AS id,
  _wakeup.ts AS ts,
  _wakeup.end_ts,
  IIF(_wakeup.state IS NULL OR _wakeup.state = 'S', 0, 1) AS is_kernel,
  _wakeup.utid,
  _wakeup.state,
  _wakeup.blocked_function
FROM _wakeup
JOIN _waker_map USING(waker_id);

-- The inverse of thread_executing_spans. All the sleeping periods between thread_executing_spans.
CREATE or replace PERFETTO TABLE _sleeping_span
AS
WITH
  x AS (
    SELECT
      id,
      ts,
      lag(end_ts) OVER (PARTITION BY utid ORDER BY id) AS prev_end_ts,
      utid
    FROM _wakeup_chain
  )
SELECT
  ts - prev_end_ts AS dur, prev_end_ts AS ts, id AS root_id, utid AS root_utid
FROM x
WHERE ts IS NOT NULL;

--

INCLUDE PERFETTO MODULE graphs.search;

CREATE OR REPLACE
  PERFETTO MACRO _critical_path_partition(_critical_path_table TableOrSubquery)
RETURNS TableOrSubquery
AS (
  WITH
    x AS (
      SELECT
        lead(ts) OVER (PARTITION BY root_node_id ORDER BY node_id) AS ts,
        node_id,
        ts AS node_ts,
        root_node_id,
        utid AS node_utid
      FROM $_critical_path_table
      JOIN _wakeup_chain
        ON node_id = id
    )
  SELECT node_ts AS ts, root_node_id, node_id, ts - node_ts AS dur, node_utid FROM x
);

CREATE OR REPLACE PERFETTO TABLE _sleeping_span
AS
WITH
  x AS (
    SELECT
      id,
      ts,
      lag(end_ts) OVER (PARTITION BY utid ORDER BY id) AS prev_end_ts,
      utid
    FROM _wakeup_chain
  )
SELECT
  ts - prev_end_ts AS dur, prev_end_ts AS ts, id AS root_node_id, utid AS root_utid
FROM x
WHERE ts IS NOT NULL;

CREATE OR REPLACE PERFETTO TABLE _userspace
AS
SELECT g.*
FROM
  graph_reachable_dfs_bounded
    !(
      (
        SELECT
          id AS source_node_id,
          COALESCE(IIF(is_kernel, prev_id, parent_id), id) AS dest_node_id
        FROM _wakeup_chain
      ),
      (
        SELECT id AS start_node_id, COALESCE(prev_id, id) AS end_node_id
        FROM _wakeup_chain
      ))
      g;

CREATE OR REPLACE PERFETTO TABLE _userspace_partition
AS SELECT * FROM _critical_path_partition!(_userspace);

DROP TABLE IF EXISTS _userspace_critical_path_sp;
CREATE VIRTUAL TABLE _userspace_critical_path_sp
USING
  span_join(
    _userspace_partition partitioned root_node_id, _sleeping_span partitioned root_node_id);

CREATE OR REPLACE PERFETTO VIEW _userspace_critical_path
AS
SELECT ts, dur, root_node_id, node_id, root_utid, node_utid, 0 AS is_kernel FROM _userspace_critical_path_sp
UNION ALL
SELECT
  ts,
  end_ts - ts AS dur,
  id AS root_node_id,
  id AS node_id,
  utid AS root_utid,
  utid AS node_utid,
  0 AS is_kernel
FROM _wakeup_chain;

CREATE OR REPLACE PERFETTO TABLE _kernel_graph
AS
SELECT g.*
FROM
  graph_reachable_dfs_bounded
    !((SELECT id AS source_node_id, COALESCE(parent_id, id) AS dest_node_id FROM _wakeup_chain),
      (
        SELECT
          id AS start_node_id,
          COALESCE(prev_id, id) AS end_node_id
        FROM _wakeup_chain
        WHERE is_kernel = 1
      ))g;

CREATE OR REPLACE PERFETTO TABLE _kernel
AS
WITH
  _userspace_nodes AS (
    SELECT
      _userspace.root_node_id,
      _userspace.node_id,
      _wakeup_chain.utid AS root_utid,
      _wakeup_chain.prev_end_ts AS root_prev_end_ts
    FROM _userspace
    JOIN _wakeup_chain
      ON _wakeup_chain.id = _userspace.node_id
  )
SELECT _userspace_nodes.root_node_id, _userspace_nodes.root_utid, _userspace_nodes.root_prev_end_ts, _kernel_graph.node_id
FROM _kernel_graph
JOIN _userspace_nodes
  ON _userspace_nodes.node_id = _kernel_graph.root_node_id;

CREATE OR REPLACE PERFETTO TABLE _kernel_bounds
AS
SELECT
  _kernel.*,
  _wakeup_chain.ts AS kernel_ts,
  _wakeup_chain.id AS kernel_node_id,
  _wakeup_chain.prev_end_ts AS kernel_prev_end_ts,
  MAX(_wakeup_chain.prev_end_ts, _kernel.root_prev_end_ts) AS prev_end_ts
FROM _kernel
JOIN _wakeup_chain
  ON _wakeup_chain.id = _kernel.node_id;

CREATE OR REPLACE PERFETTO TABLE _kernel_partition
AS SELECT * FROM _critical_path_partition!(_kernel_graph);

DROP TABLE IF EXISTS _kernel_critical_path;
CREATE VIRTUAL TABLE _kernel_critical_path
USING
  span_join(
    _kernel_partition partitioned root_node_id, _sleeping_span partitioned root_node_id);

CREATE OR REPLACE PERFETTO TABLE _critical_path
AS
WITH
  x AS (
    SELECT ts, dur, root_node_id AS root_id, node_id AS id, node_utid AS utid, root_utid, 0 AS is_kernel
    FROM _userspace_critical_path
    UNION ALL
    SELECT ts, dur, root_node_id AS root_id, node_id AS id, node_utid AS utid, root_utid, 1 AS is_kernel
    FROM _kernel_critical_path
  )
SELECT *
FROM x
GROUP BY root_id, root_utid, ts
HAVING is_kernel = MAX(is_kernel);
