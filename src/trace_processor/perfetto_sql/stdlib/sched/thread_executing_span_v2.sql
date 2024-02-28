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

CREATE OR REPLACE PERFETTO VIEW _runnable_state
AS
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.utid,
  thread_state.waker_id,
  thread_state.waker_utid
FROM thread_state
WHERE
  thread_state.dur != -1
  AND thread_state.waker_utid IS NOT NULL
  AND (thread_state.irq_context = 0 OR thread_state.irq_context IS NULL);

CREATE OR REPLACE PERFETTO VIEW _first_runnable_state
AS
WITH
  first_state AS (
    SELECT
      MIN(thread_state.id) AS id
    FROM thread_state
    GROUP BY utid
  )
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.utid,
  thread_state.waker_id,
  thread_state.waker_utid
FROM thread_state
JOIN first_state
  USING (id)
WHERE
  thread_state.dur != -1
  AND thread_state.state = 'R'
  AND (thread_state.irq_context = 0 OR thread_state.irq_context IS NULL);

CREATE OR REPLACE PERFETTO VIEW _sleep_state
AS
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.blocked_function,
  thread_state.utid
FROM thread_state
WHERE dur != -1 AND (state = 'S' OR state = 'D' OR state = 'I');

CREATE OR REPLACE PERFETTO VIEW _thread_end_ts
AS
SELECT
  MAX(ts) + dur AS end_ts,
  utid
FROM thread_state
WHERE dur != -1
GROUP BY utid;

CREATE OR REPLACE PERFETTO VIEW _first_sleep_state
AS
SELECT
  MIN(s.id) AS id,
  s.ts,
  s.dur,
  s.state,
  s.blocked_function,
  s.utid
FROM _sleep_state s
JOIN _runnable_state r
  ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
GROUP BY s.utid;

CREATE OR REPLACE PERFETTO TABLE _wakeup
AS
SELECT
  s.state,
  r.id,
  r.ts AS ts,
  r.utid AS utid,
  r.waker_id,
  r.waker_utid,
  IFNULL(LEAD(s.ts, 1) OVER (PARTITION BY r.utid ORDER BY r.ts), thread_end.end_ts) AS end_ts
FROM _runnable_state r
JOIN _sleep_state s
  ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
LEFT JOIN _thread_end_ts thread_end
  USING (utid)
UNION ALL
SELECT
  NULL AS state,
  r.id,
  r.ts,
  r.utid AS utid,
  r.waker_id,
  r.waker_utid,
  IFNULL(s.ts, thread_end.end_ts) AS end_ts
FROM _first_runnable_state r
LEFT JOIN _first_sleep_state s
  ON s.utid = r.utid
LEFT JOIN _thread_end_ts thread_end
  USING (utid);

CREATE OR REPLACE PERFETTO TABLE _waker_map
AS
WITH
  x AS (
    SELECT
      id AS waker_id,
      state,
      max(id)
        filter(WHERE waker_utid IS NOT NULL AND (irq_context != 1 OR irq_context IS NULL))
          OVER (PARTITION BY utid ORDER BY id) AS id
    FROM thread_state
    WHERE (state = 'R' AND waker_utid IS NOT NULL) OR state = 'Running'
  )
SELECT id, waker_id FROM x WHERE state = 'Running';

CREATE OR REPLACE PERFETTO TABLE _wakeup_chain
AS
SELECT
  IFNULL(_waker_map.id, _wakeup.id) AS parent_node_id,
  IFNULL(LAG(_wakeup.id) OVER (PARTITION BY _wakeup.utid ORDER BY _wakeup.ts), _wakeup.id) AS prev_node_id,
  IFNULL(LAG(_wakeup.end_ts) OVER (PARTITION BY _wakeup.utid ORDER BY _wakeup.ts), trace_start()) AS prev_end_ts,
  _wakeup.id AS node_id,
  _wakeup.ts AS node_ts,
  _wakeup.end_ts - _wakeup.ts AS node_dur,
  IIF(_wakeup.state IS NULL OR _wakeup.state = 'S', 0, 1) AS is_node_kernel,
  _wakeup.utid AS node_utid
FROM _wakeup
JOIN _waker_map USING(waker_id);

CREATE OR REPLACE PERFETTO TABLE _sleeping_span
AS
WITH
  x AS (
    SELECT
      node_id,
      node_ts,
      lag(node_ts + node_dur) OVER (PARTITION BY node_utid ORDER BY node_id) AS prev_end_ts,
      node_utid
    FROM _wakeup_chain
  )
SELECT
  node_ts - prev_end_ts AS dur, prev_end_ts AS ts, node_id AS root_node_id, node_utid AS root_utid
FROM x
WHERE ts IS NOT NULL;

CREATE OR REPLACE
  PERFETTO MACRO _critical_path_partition(_critical_path_table TableOrSubquery)
RETURNS TableOrSubquery
AS (
  WITH
    x AS (
      SELECT
        lead(node_ts) OVER (PARTITION BY root_node_id ORDER BY node_id) AS ts,
        node_id,
        node_ts,
        root_node_id,
        node_utid
      FROM $_critical_path_table
      JOIN _wakeup_chain
        USING (node_id)
    )
  SELECT node_ts AS ts, root_node_id, node_id, ts - node_ts AS dur, node_utid FROM x
);
------

INCLUDE PERFETTO MODULE graphs.search;

CREATE OR REPLACE PERFETTO TABLE _userspace
AS
SELECT g.*
FROM
  graph_reachable_dfs_bounded
    !(
      (
        SELECT
          node_id AS source_node_id,
          IIF(is_node_kernel, prev_node_id, parent_node_id) AS dest_node_id
        FROM _wakeup_chain
      ),
      (
        SELECT node_id, node_id AS start_node_id, prev_node_id AS end_node_id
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
  node_ts AS ts,
  node_dur AS dur,
  node_id AS root_node_id,
  node_id,
  node_utid AS root_utid,
  node_utid AS utid,
  0 AS is_kernel
FROM _wakeup_chain;

CREATE OR REPLACE PERFETTO TABLE _kernel_graph
AS
SELECT g.*
FROM
  graph_reachable_dfs_bounded
    !((SELECT node_id AS source_node_id, parent_node_id AS dest_node_id FROM _wakeup_chain),
      (
        SELECT
          _wakeup_chain.node_id AS start_node_id,
          _wakeup_chain.prev_node_id AS end_node_id
        FROM _wakeup_chain
        WHERE is_node_kernel = 1
      ))g;

CREATE OR REPLACE PERFETTO TABLE _kernel
AS
WITH
  _userspace_nodes AS (
    SELECT
      _userspace.root_node_id,
      _userspace.node_id,
      _wakeup_chain.node_utid AS root_utid,
      _wakeup_chain.node_utid AS root_prev_end_ts
    FROM _userspace
    JOIN _wakeup_chain
      ON _wakeup_chain.node_id = _userspace.node_id
  )
SELECT _userspace_nodes.root_node_id, _userspace_nodes.root_utid, _userspace_nodes.root_prev_end_ts, _kernel_graph.node_id
FROM _kernel_graph
JOIN _userspace_nodes
  ON _userspace_nodes.node_id = _kernel_graph.root_node_id;

CREATE OR REPLACE PERFETTO TABLE _kernel_bounds
AS
SELECT
  _kernel.*,
  _wakeup_chain.node_ts AS kernel_ts,
  _wakeup_chain.node_id AS kernel_node_id,
  _wakeup_chain.prev_end_ts AS kernel_prev_end_ts,
  MAX(_wakeup_chain.prev_end_ts, _kernel.root_prev_end_ts) AS prev_end_ts
FROM _kernel
JOIN _wakeup_chain
  ON _wakeup_chain.node_id = _kernel.node_id;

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
    SELECT ts, dur, root_node_id, node_id, node_utid, root_utid, 0 AS is_kernel
    FROM _userspace_critical_path
    UNION ALL
    SELECT ts, dur, root_node_id, node_id, node_utid, root_utid, 1 AS is_kernel
    FROM _kernel_critical_path
  )
SELECT *, node_id AS id, 'thread_state' AS table_name
FROM x
GROUP BY root_node_id, root_utid, ts
HAVING is_kernel = MAX(is_kernel);
