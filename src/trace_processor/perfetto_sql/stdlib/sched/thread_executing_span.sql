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

INCLUDE PERFETTO MODULE graphs.search;
INCLUDE PERFETTO MODULE intervals.overlap;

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
CREATE PERFETTO TABLE _runnable_state
AS
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.utid,
  thread_state.waker_id,
  thread_state.waker_utid,
  IIF(thread_state.irq_context = 0 OR thread_state.irq_context IS NULL, IFNULL(thread_state.io_wait, 0), 1) AS is_irq
FROM thread_state
WHERE
  thread_state.dur != -1
  AND thread_state.waker_id IS NOT NULL;

-- Similar to |_runnable_state| but finds the first runnable state at thread.
CREATE PERFETTO TABLE _first_runnable_state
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
  thread_state.waker_utid,
  IIF(thread_state.irq_context = 0 OR thread_state.irq_context IS NULL, IFNULL(thread_state.io_wait, 0), 1) AS is_irq
FROM thread_state
JOIN first_state
  USING (id)
WHERE
  thread_state.dur != -1
  AND thread_state.state = 'R';

--
-- Finds all sleep states including interruptible (S) and uninterruptible (D).
CREATE PERFETTO TABLE _sleep_state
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
CREATE PERFETTO TABLE _thread_end_ts
AS
SELECT
  MAX(ts) + dur AS end_ts,
  utid
FROM thread_state
WHERE dur != -1
GROUP BY utid;

-- Similar to |_sleep_state| but finds the first sleep state in a thread.
CREATE PERFETTO TABLE _first_sleep_state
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
WITH
  all_wakeups AS (
    SELECT
      s.state,
      s.blocked_function,
      r.id,
      r.ts AS ts,
      r.utid AS utid,
      r.waker_id,
      r.waker_utid,
      s.ts AS prev_end_ts,
      is_irq
    FROM _runnable_state r
    JOIN _sleep_state s
      ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
    UNION ALL
    SELECT
      NULL AS state,
      NULL AS blocked_function,
      r.id,
      r.ts,
      r.utid AS utid,
      r.waker_id,
      r.waker_utid,
      NULL AS prev_end_ts,
      is_irq
    FROM _first_runnable_state r
    LEFT JOIN _first_sleep_state s
      ON s.utid = r.utid
  )
SELECT
  all_wakeups.*, thread_end.end_ts AS thread_end_ts
FROM all_wakeups
LEFT JOIN _thread_end_ts thread_end
  USING (utid);

-- Mapping from running thread state to runnable
-- TODO(zezeozue): Switch to use `sched_previous_runnable_on_thread`.
CREATE PERFETTO TABLE _wakeup_map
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
      MAX(id)
        filter(WHERE state = 'R')
          OVER (PARTITION BY utid ORDER BY id) AS id
    FROM x
  )
SELECT id, waker_id FROM y WHERE state = 'Running' ORDER BY waker_id;

--
-- Builds the parent-child chain from all thread_executing_spans. The parent is the waker and
-- child is the wakee.
--
-- Note that this doesn't include the roots. We'll compute the roots below.
-- This two step process improves performance because it's more efficient to scan
-- parent and find a child between than to scan child and find the parent it lies between.
CREATE PERFETTO TABLE _wakeup_graph_raw
AS
WITH
  _wakeup_events AS (
    SELECT
      utid,
      thread_end_ts,
      IIF(is_irq, 'IRQ', state) AS idle_state,
      blocked_function AS idle_reason,
      _wakeup.id,
      IIF(is_irq, NULL, _wakeup_map.id) AS waker_id,
      _wakeup.ts,
      prev_end_ts AS idle_ts,
      IIF(is_irq OR _wakeup_map.id IS NULL OR (state IS NOT NULL AND state != 'S'), 1, 0)
        AS is_idle_reason_self
    FROM _wakeup
    LEFT JOIN _wakeup_map
      USING (waker_id)
  )
SELECT
  utid,
  id,
  waker_id,
  ts,
  idle_state,
  idle_reason,
  idle_ts,
  is_idle_reason_self,
  LAG(id) OVER (PARTITION BY utid ORDER BY ts) AS prev_id,
  LEAD(id) OVER (PARTITION BY utid ORDER BY ts) AS next_id,
  IFNULL(LEAD(idle_ts) OVER (PARTITION BY utid ORDER BY ts), thread_end_ts) AS next_idle_ts,
  LEAD(is_idle_reason_self) OVER (PARTITION BY utid ORDER BY ts) AS is_next_idle_reason_self
FROM _wakeup_events
ORDER BY id;

CREATE PERFETTO TABLE _wakeup_graph_clean
AS
SELECT id, prev_id, waker_id, next_id, ts, next_idle_ts - ts AS dur FROM _wakeup_graph_raw;

CREATE PERFETTO TABLE _wakeup_graph_recreated
AS
SELECT
  cur.*, cur.ts + cur.dur AS next_idle_ts,
  IFNULL(prev.ts + prev.dur, trace_start()) AS idle_ts
FROM _wakeup_graph_clean cur
LEFT JOIN _wakeup_graph_clean prev
  ON cur.prev_id = prev.id;

CREATE PERFETTO TABLE _wakeup_graph AS
SELECT
  raw.utid,
  wakeup.id,
  wakeup.waker_id,
  wakeup.ts,
  raw.idle_state,
  raw.idle_reason,
  wakeup.idle_ts,
  raw.is_idle_reason_self,
  wakeup.prev_id,
  wakeup.next_id,
  wakeup.next_idle_ts,
  raw.is_next_idle_reason_self
FROM _wakeup_graph_recreated wakeup
JOIN _wakeup_graph_raw raw USING(id)
ORDER BY id;

CREATE PERFETTO TABLE _wakeup_edges
AS
SELECT id AS source_node_id, prev_id AS dest_node_id
FROM _wakeup_graph_raw
WHERE is_idle_reason_self = 1
UNION ALL
SELECT id AS source_node_id, waker_id AS dest_node_id FROM _wakeup_graph_raw;

-- Given a set of critical paths identified by their |root_node_ids|, flattens
-- the critical path tasks such that there are no overlapping intervals. The end of a
-- task in the critical path is the start of the following task in the critical path.
CREATE PERFETTO MACRO _flatten_critical_path_tasks(_critical_path_table TableOrSubquery,
                                                   _node_table TableOrSubquery)
RETURNS TableOrSubquery
AS (
  WITH
    x AS (
      SELECT
        LEAD(node.ts) OVER (PARTITION BY cr.root_id ORDER BY cr.id) AS next_ts,
        cr.id,
        node.ts,
        cr.root_id,
        cr.parent_id
      FROM $_critical_path_table cr
      JOIN $_node_table node USING(id)
    )
  SELECT ts, root_id, parent_id, id, next_ts - ts AS dur FROM x
);

-- Converts a table with <ts, dur, utid> columns to a unique set of wakeup roots <id> that
-- completely cover the time intervals.
CREATE PERFETTO MACRO _intervals_to_roots(source_table TableOrSubQuery, node_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH _interval_to_root_nodes AS (
      SELECT * FROM $node_table
    ),
    source AS (
      SELECT * FROM $source_table
    ),
    thread_bounds AS (
      SELECT utid, MIN(ts) AS min_start, MAX(ts) AS max_start FROM _interval_to_root_nodes GROUP BY utid
    ),
    start AS (
      SELECT
        _interval_to_root_nodes.utid, max(_interval_to_root_nodes.id) AS start_id, source.ts, source.dur
      FROM _interval_to_root_nodes
      JOIN thread_bounds
        USING (utid)
      JOIN source
        ON source.utid = _interval_to_root_nodes.utid AND MAX(source.ts, min_start) >= _interval_to_root_nodes.ts
      GROUP BY source.ts, source.utid
    ),
      END AS (
        SELECT
          _interval_to_root_nodes.utid, min(_interval_to_root_nodes.id) AS end_id, source.ts, source.dur
        FROM _interval_to_root_nodes
        JOIN thread_bounds
          USING (utid)
        JOIN source
          ON
            source.utid = _interval_to_root_nodes.utid
            AND MIN((source.ts + source.dur), max_start) <= _interval_to_root_nodes.ts
        GROUP BY source.ts, source.utid
      ),
    bound AS (
      SELECT start.utid, start.ts, start.dur, start_id, end_id
      FROM start
      JOIN END
        ON start.ts = end.ts AND start.dur = end.dur AND start.utid = end.utid
    )
  SELECT DISTINCT _interval_to_root_nodes.id
  FROM bound
  JOIN _interval_to_root_nodes
    ON _interval_to_root_nodes.id BETWEEN start_id AND end_id AND _interval_to_root_nodes.utid = bound.utid
);

-- Flattens overlapping tasks within a critical path and flattens overlapping critical paths.
CREATE PERFETTO MACRO _flatten_critical_paths(critical_path_table TableOrSubquery, node_table TableOrSubquery)
RETURNS TableOrSubquery
AS (
  WITH
    span_starts AS (
      SELECT
        MAX(cr.ts, idle_ts) AS ts,
        idle.ts AS idle_end_ts,
        cr.ts + cr.dur AS cr_end_ts,
        cr.id,
        cr.root_id,
        cr.parent_id
      FROM
        _flatten_critical_path_tasks!($critical_path_table, $node_table) cr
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

-- Generates a critical path.
CREATE PERFETTO MACRO _critical_path(
        critical_path_table TableOrSubquery, node_table TableOrSubquery)
RETURNS TableOrSubquery
AS (
    SELECT root_id, parent_id, id, ts, dur
    FROM _flatten_critical_paths !($critical_path_table, $node_table)
    UNION ALL
    SELECT cr.root_id, cr.parent_id, node.id, node.ts, node.next_idle_ts - node.ts AS dur
    FROM $critical_path_table cr
    JOIN $node_table node
      ON parent_id = node.id
);

CREATE PERFETTO MACRO _critical_path_bounds(roots_table TableOrSubQuery, node_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH root_bounds AS (
    SELECT MIN(id) AS min_root_id, MAX(id) AS max_root_id FROM (SELECT * FROM $roots_table)
  )
  SELECT COALESCE($node_table.prev_id, min_root_id) AS min_wakeup, max_root_id AS max_wakeup
  FROM root_bounds
  JOIN $node_table ON id = min_root_id
);

-- Generates the critical path for only the set of roots <id> passed in.
-- _intervals_to_roots can be used to generate root ids from a given time interval.
-- This can be used to genrate the critical path over sparse regions of a trace, e.g
-- binder transactions. It might be more efficient to generate the _critical_path
-- for the entire trace, see _thread_executing_span_critical_path_all, but for a
-- per-process susbset of binder txns for instance, this is likely faster.
CREATE PERFETTO MACRO _userspace_critical_path(userspace_roots_table TableOrSubQuery,
                                               userspace_bounds TableOrSubQuery,
                                               node_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH nodes AS (
      SELECT * FROM $node_table
    ),
    userspace_graph AS (
      SELECT
        id AS source_node_id,
        COALESCE(IIF(is_idle_reason_self, prev_id, waker_id), id) AS dest_node_id,
        id - COALESCE(IIF(is_idle_reason_self, prev_id, waker_id), id) AS edge_weight
      FROM nodes
      JOIN (SELECT * FROM $userspace_bounds)
      WHERE id BETWEEN min_wakeup AND max_wakeup
    ),
    userspace_root AS (
      SELECT
        nodes.id AS root_node_id,
        nodes.id - COALESCE(prev_id, nodes.id) AS root_target_weight
      FROM nodes
      JOIN (SELECT * FROM $userspace_roots_table) USING (id)
    )
    SELECT DISTINCT
      root_node_id AS root_id,
      root_node_id AS parent_id,
      node_id AS id
     FROM graph_reachable_weight_bounded_dfs !(userspace_graph, userspace_root, 1) cr
);

CREATE PERFETTO MACRO _kernel_critical_path(userspace_critical_path_table TableOrSubQuery,
                                            kernel_bounds TableOrSubQuery, node_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
  WITH nodes AS (
      SELECT * FROM $node_table
    ),
    userspace_critical_path AS (
      SELECT cr.*, node.is_idle_reason_self FROM $userspace_critical_path_table cr
      JOIN $node_table node USING(id)
    ),
    kernel_nodes AS (
      SELECT root_id, userspace_critical_path.id
      FROM userspace_critical_path
      JOIN nodes
        ON nodes.id = root_id
      WHERE
        userspace_critical_path.is_idle_reason_self AND userspace_critical_path.id > nodes.prev_id
    ),
    kernel_graph AS (
      SELECT
        id AS source_node_id,
        COALESCE(waker_id, id) AS dest_node_id,
        id - COALESCE(waker_id, id) AS edge_weight
      FROM nodes
      JOIN (SELECT * FROM $kernel_bounds)
      WHERE id BETWEEN min_wakeup AND max_wakeup
    ),
    kernel_root AS (
      SELECT
        nodes.id AS root_node_id,
        nodes.id - COALESCE(prev_id, nodes.id) AS root_target_weight
      FROM nodes
      JOIN (SELECT DISTINCT id FROM kernel_nodes) USING (id)
    )
      SELECT DISTINCT
        kernel_nodes.root_id,
        cr.root_node_id AS parent_id,
        cr.node_id AS id
      FROM graph_reachable_weight_bounded_dfs !(kernel_graph, kernel_root, 1) cr
      JOIN kernel_nodes ON kernel_nodes.id = cr.root_node_id
);

CREATE PERFETTO MACRO _merged_critical_path(userspace_critical_path_table TableOrSubQuery,
                                            kernel_critical_path_table TableOrSubQuery,
                                            node_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
WITH userspace_critical_path AS (
    SELECT
      cr.root_id,
      cr.parent_id,
      IIF(node.is_next_idle_reason_self, node.next_id, cr.id) AS id,
      cr.ts,
      cr.dur
    FROM _critical_path!($userspace_critical_path_table, $node_table) cr
    JOIN $node_table node
      USING (id)
  ),
  kernel_critical_path AS (
    SELECT
      kernel_cr.root_id,
      IIF(kernel_cr.id = kernel_cr.parent_id, node.next_id, kernel_cr.parent_id) AS parent_id,
      kernel_cr.id,
      MAX(kernel_cr.ts, userspace_cr.ts) AS ts,
      MIN(kernel_cr.ts + kernel_cr.dur, userspace_cr.ts + userspace_cr.dur)
        - MAX(kernel_cr.ts, userspace_cr.ts) AS dur
    FROM _critical_path!($kernel_critical_path_table, $node_table) kernel_cr
    JOIN $node_table node
      ON kernel_cr.parent_id = node.id
    JOIN userspace_critical_path userspace_cr
      ON userspace_cr.id = kernel_cr.parent_id AND userspace_cr.root_id = kernel_cr.root_id
  ),
    merged_critical_path AS (
      SELECT DISTINCT * FROM userspace_critical_path
      UNION ALL
      SELECT DISTINCT * FROM kernel_critical_path
      WHERE id != parent_id
    ),
    roots_critical_path AS (
      SELECT root_id, min(ts) AS root_ts, max(ts + dur) - min(ts) AS root_dur
      FROM userspace_critical_path
      GROUP BY root_id
    ),
    roots_and_merged_critical_path AS (
      SELECT
        root_id,
        root_ts,
        root_dur,
        parent_id,
        id,
        ts,
        dur
      FROM merged_critical_path
      JOIN roots_critical_path USING(root_id)
    )
    SELECT
      flat.root_id,
      flat.id,
      flat.ts,
      flat.dur
    FROM
    _intervals_flatten!(roots_and_merged_critical_path) flat
    WHERE flat.dur > 0
    GROUP BY flat.root_id, flat.ts
);

CREATE PERFETTO MACRO _critical_path_by_roots(roots_table TableOrSubQuery,
                                              node_table TableOrSubQuery)
RETURNS TableOrSubQuery
AS (
    WITH wakeup_bounds AS (
      SELECT * FROM _critical_path_bounds!($roots_table, $node_table)
    ),
    userspace_critical_path_by_roots AS (
      SELECT * FROM _userspace_critical_path!($roots_table, wakeup_bounds, $node_table)
    ),
    kernel_critical_path_by_roots AS (
      SELECT * FROM _kernel_critical_path!(userspace_critical_path_by_roots, wakeup_bounds, $node_table)
    ) SELECT * FROM _merged_critical_path!(userspace_critical_path_by_roots,
                                           kernel_critical_path_by_roots, $node_table)
);

-- Generates the critical path for only the time intervals for the utids given.
-- Currently expensive because of naive interval_intersect implementation.
-- Prefer _critical_paths_by_roots for performance. This is useful for a small
-- set of intervals, e.g app startups in a trace.
CREATE PERFETTO MACRO _critical_path_by_intervals(intervals_table TableOrSubQuery, node_table TableOrSubQuery)
RETURNS TableOrSubQuery AS (
  WITH interval_nodes AS (
    SELECT * FROM $node_table
  ), span_starts AS (
    SELECT
      interval_nodes.utid AS root_utid,
      root_id,
      span.id,
      MAX(span.ts, intervals.ts) AS ts,
      MIN(span.ts + span.dur, intervals.ts + intervals.dur) AS end_ts
    FROM _critical_path_by_roots!(_intervals_to_roots!($intervals_table, $node_table), interval_nodes) span
    JOIN interval_nodes ON interval_nodes.id = root_id
    -- TODO(zezeozue): Replace with interval_intersect when partitions are supported
    JOIN (SELECT * FROM $intervals_table) intervals ON interval_nodes.utid = intervals.utid
        AND ((span.ts BETWEEN intervals.ts AND intervals.ts + intervals.dur)
             OR (intervals.ts BETWEEN span.ts AND span.ts + span.dur))
  ) SELECT
      span_starts.root_utid,
      span_starts.root_id,
      span_starts.id,
      span_starts.ts,
      span_starts.end_ts - span_starts.ts AS dur,
      interval_nodes.utid AS utid
    FROM span_starts
    JOIN interval_nodes USING(id));

-- Generates the critical path for a given utid over the <ts, dur> interval.
-- The duration of a thread executing span in the critical path is the range between the
-- start of the thread_executing_span and the start of the next span in the critical path.
CREATE PERFETTO FUNCTION _thread_executing_span_critical_path(
  -- Utid of the thread to compute the critical path for.
  root_utid INT,
  -- Timestamp.
  ts LONG,
  -- Duration.
  dur LONG)
RETURNS TABLE(
  -- Thread Utid the critical path was filtered to.
  root_utid INT,
  -- Id of thread executing span following the sleeping thread state for which the critical path is computed.
  root_id INT,
  -- Id of the first (runnable) thread state in thread_executing_span.
  id INT,
  -- Timestamp of first thread_state in thread_executing_span.
  ts LONG,
  -- Duration of thread_executing_span.
  dur LONG,
  -- Utid of thread with thread_state.
  utid INT
) AS
SELECT * FROM _critical_path_by_intervals!((SELECT $root_utid AS utid, $ts as ts, $dur AS dur), _wakeup_graph);
