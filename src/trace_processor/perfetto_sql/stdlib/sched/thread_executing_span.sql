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

-- A 'thread_executing_span' is thread_state span starting with a runnable slice
-- until the next runnable slice that's woken up by a process (as opposed
-- to an interrupt). Note that within a 'thread_executing_span' we can have sleep
-- spans blocked on an interrupt.
-- We consider the id of this span to be the id of the first thread_state in the span.

--
-- Finds all runnable states that are woken up by a process.
--
-- We achieve this by checking that the |thread_state.irq_context|
-- value is NOT 1. In otherwords, it is either 0 or NULL. The NULL check
-- is important to support older Android versions.
--
-- On older versions of Android (<U). We don't have IRQ context information,
-- so this table might contain wakeups from interrupt context, consequently, the
-- wakeup graph generated might not be accurate.
--

INCLUDE PERFETTO MODULE graphs.search;

CREATE PERFETTO VIEW _runnable_state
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

-- Similar to |_runnable_state| but finds the first runnable state at thread.
CREATE PERFETTO VIEW _first_runnable_state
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

--
-- Finds all sleep states including interruptible (S) and uninterruptible (D).
CREATE PERFETTO VIEW _sleep_state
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

--
-- Finds the last execution for every thread to end executing_spans without a Sleep.
--
CREATE PERFETTO VIEW _thread_end_ts
AS
SELECT
  MAX(ts) + dur AS end_ts,
  utid
FROM thread_state
WHERE dur != -1
GROUP BY utid;

-- Similar to |_sleep_state| but finds the first sleep state in a thread.
CREATE PERFETTO VIEW _first_sleep_state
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

--
-- Finds all neighbouring ('Sleeping', 'Runnable') thread_states pairs from the same thread.
-- More succintly, pairs of S[n-1]-R[n] where R is woken by a process context and S is an
-- interruptible or uninterruptible sleep state.
--
-- This is achieved by joining the |_runnable_state|.ts with the
-- |_sleep_state|.|ts + dur|.
--
-- With the S-R pairs of a thread, we can re-align to [R-S) intervals with LEADS and LAGS.
--
-- Given the following thread_states on a thread:
-- S0__|R0__Running0___|S1__|R1__Running1___|S2__|R2__Running2__S2|.
--
-- We have 3 thread_executing_spans: [R0, S0), [R1, S1), [R2, S2).
--
-- We define the following markers in this table:
--
-- prev_id          = R0_id.
--
-- prev_end_ts      = S0_ts.
-- state            = 'S' or 'D'.
-- blocked_function = <kernel blocking function>
--
-- id               = R1_id.
-- ts               = R1_ts.
--
-- end_ts           = S1_ts.
CREATE PERFETTO TABLE _wakeup
AS
SELECT
  s.state,
  s.blocked_function,
  r.id,
  r.ts AS ts,
  r.utid AS utid,
  r.waker_id,
  r.waker_utid,
  IFNULL(LEAD(s.ts) OVER (PARTITION BY r.utid ORDER BY r.ts), thread_end.end_ts) AS end_ts,
  s.ts AS prev_end_ts,
  LAG(r.id) OVER (PARTITION BY r.utid ORDER BY r.ts) AS prev_id
FROM _runnable_state r
JOIN _sleep_state s
  ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
LEFT JOIN _thread_end_ts thread_end
  USING (utid)
UNION ALL
SELECT
  NULL AS state,
  NULL AS blocked_function,
  r.id,
  r.ts,
  r.utid AS utid,
  r.waker_id,
  r.waker_utid,
  IFNULL(s.ts, thread_end.end_ts) AS end_ts,
  NULL AS prev_end_ts,
  NULL AS prev_id
FROM _first_runnable_state r
LEFT JOIN _first_sleep_state s
  ON s.utid = r.utid
LEFT JOIN _thread_end_ts thread_end
  USING (utid);

-- Mapping from running thread state to runnable
CREATE PERFETTO TABLE _waker_map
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
CREATE PERFETTO TABLE _wakeup_chain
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

-- The inverse of thread_executing_spans. All the sleeping periods between thread_executing_spans.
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
