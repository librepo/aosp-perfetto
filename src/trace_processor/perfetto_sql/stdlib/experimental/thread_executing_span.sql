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

INCLUDE PERFETTO MODULE common.slices;
INCLUDE PERFETTO MODULE experimental.flat_slices;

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
CREATE VIEW internal_runnable_state
AS
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.utid,
  thread_state.waker_utid
FROM thread_state
WHERE thread_state.dur != -1 AND thread_state.waker_utid IS NOT NULL
   AND (thread_state.irq_context = 0 OR thread_state.irq_context IS NULL);

-- Similar to |internal_runnable_state| but finds the first runnable state at thread.
CREATE VIEW internal_first_runnable_state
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
  thread_state.waker_utid
FROM thread_state
JOIN first_state USING (id)
WHERE thread_state.dur != -1 AND thread_state.state = 'R';

--
-- Finds all sleep states including interruptible (S) and uninterruptible (D).
CREATE VIEW internal_sleep_state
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
CREATE VIEW internal_thread_end_ts
AS
SELECT
  MAX(ts) + dur AS end_ts,
  utid
FROM thread_state
WHERE dur != -1
GROUP BY utid;

-- Similar to |internal_sleep_state| but finds the first sleep state in a thread.
CREATE VIEW internal_first_sleep_state
AS
SELECT
  MIN(s.id) AS id,
  s.ts,
  s.dur,
  s.state,
  s.blocked_function,
  s.utid
FROM internal_sleep_state s
JOIN internal_runnable_state r
  ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
GROUP BY s.utid;

--
-- Finds all neighbouring ('Sleeping', 'Runnable') thread_states pairs from the same thread.
-- More succintly, pairs of S[n-1]-R[n] where R is woken by a process context and S is an
-- interruptible or uninterruptible sleep state.
--
-- This is achieved by joining the |internal_runnable_state|.ts with the
-- |internal_sleep_state|.|ts + dur|.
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
-- prev_start_id    = R0_id.
-- prev_start_ts    = R0_ts.
-- prev_start_dur   = R0_dur.
-- prev_start_state = 'R'.
--
-- prev_end_id      = S0_id.
-- prev_end_ts      = S0_ts.
-- prev_end_dur     = S0_dur.
-- prev_end_state   = 'S' or 'D'.
--
-- start_id         = R1_id.
-- start_ts         = R1_ts.
-- start_dur        = R1_dur.
-- start_state      = 'R'.
--
-- end_id           = S1_id.
-- end_ts           = S1_ts.
-- end_dur          = S1_dur.
-- end_state        = 'S' or 'D'.
CREATE TABLE internal_wakeup AS
  SELECT
  LAG(r.id, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS prev_start_id,
  LAG(r.ts, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS prev_start_ts,
  LAG(r.dur, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS prev_start_dur,
  LAG(r.state, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS prev_start_state,
  s.id AS prev_end_id,
  s.ts AS prev_end_ts,
  s.dur AS prev_end_dur,
  s.state AS prev_end_state,
  s.blocked_function AS prev_blocked_function,
  r.id AS start_id,
  r.ts AS start_ts,
  r.dur AS start_dur,
  r.state AS start_state,
  r.utid AS utid,
  r.waker_utid,
  LEAD(s.id, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS end_id,
  IFNULL(LEAD(s.ts, 1) OVER (PARTITION BY r.utid ORDER BY r.ts), thread_end.end_ts)  AS end_ts,
  LEAD(s.dur, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS end_dur,
  LEAD(s.state, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS end_state,
  LEAD(s.blocked_function, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS blocked_function
FROM internal_runnable_state r
JOIN internal_sleep_state s
  ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
LEFT JOIN internal_thread_end_ts thread_end USING(utid)
UNION ALL
  SELECT
  NULL AS prev_start_id,
  NULL AS prev_start_ts,
  NULL AS prev_start_dur,
  NULL AS prev_start_state,
  NULL AS prev_end_id,
  NULL AS prev_end_ts,
  NULL AS prev_end_dur,
  NULL AS prev_end_state,
  NULL AS prev_blocked_function,
  r.id AS start_id,
  r.ts AS start_ts,
  r.dur AS start_dur,
  r.state AS start_state,
  r.utid AS utid,
  r.waker_utid,
  s.id AS end_id,
  IFNULL(s.ts, thread_end.end_ts)  AS end_ts,
  s.dur AS end_dur,
  s.state AS end_state,
  s.blocked_function AS blocked_function
FROM internal_first_runnable_state r
LEFT JOIN internal_first_sleep_state s
  ON s.utid = r.utid
LEFT JOIN internal_thread_end_ts thread_end USING(utid);

-- Improves performance of |internal_wakeup_chain| computation.
CREATE
  INDEX internal_wakeup_idx
ON internal_wakeup(waker_utid, start_ts);

--
-- Builds the parent-child chain from all thread_executing_spans. The parent is the waker and
-- child is the wakee.
--
-- Note that this doesn't include the roots. We'll compute the roots below.
-- This two step process improves performance because it's more efficient to scan
-- parent and find a child between than to scan child and find the parent it lies between.
CREATE VIEW internal_wakeup_chain
AS
SELECT parent.start_id AS parent_id, child.*
FROM internal_wakeup parent
JOIN internal_wakeup child
  ON (
    parent.utid = child.waker_utid
    AND child.start_ts BETWEEN parent.start_ts AND parent.end_ts);

--
-- Finds the roots of the |internal_wakeup_chain|.
CREATE PERFETTO TABLE internal_wakeup_root
AS
WITH
  internal_wakeup_root_id AS (
    SELECT DISTINCT parent_id AS id FROM internal_wakeup_chain
    EXCEPT
    SELECT DISTINCT start_id AS id FROM internal_wakeup_chain
  )
SELECT NULL AS parent_id, internal_wakeup.*
FROM internal_wakeup
JOIN internal_wakeup_root_id
  ON internal_wakeup_root_id.id = internal_wakeup.start_id;

CREATE PERFETTO TABLE internal_wakeup_leaf AS
WITH
  internal_wakeup_leaf_id AS (
    SELECT DISTINCT start_id AS id FROM internal_wakeup_chain
    EXCEPT
    SELECT DISTINCT parent_id AS id FROM internal_wakeup_chain
  )
SELECT internal_wakeup_chain.*
FROM internal_wakeup_chain
JOIN internal_wakeup_leaf_id
  ON internal_wakeup_leaf_id.id = internal_wakeup_chain.start_id;

--
-- Merges the roots and the rest of the chain.
-- TODO: Investigate why CREATE TABLE is faster
CREATE PERFETTO TABLE internal_wakeup_graph
AS
SELECT internal_wakeup_chain.*, 0 AS is_root, (internal_wakeup_leaf.start_id IS NOT NULL) AS is_leaf
FROM internal_wakeup_chain
LEFT JOIN internal_wakeup_leaf
  USING (start_id)
UNION ALL
SELECT *, 1 AS is_root, 0 AS is_leaf FROM internal_wakeup_root;

-- thread_executing_span graph of all wakeups across all processes.
-- TODO: Investigate why CREATE TABLE is faster
--
-- @column root_id            Id of thread_executing_span that initiated the wakeup of |id|.
-- @column parent_id          Id of thread_executing_span that directly woke |id|.
-- @column id                 Id of the first (runnable) thread state in thread_executing_span.
-- @column ts                 Timestamp of first thread_state in thread_executing_span.
-- @column dur                Duration of thread_executing_span.

-- @column utid               Utid of thread with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in thread_executing_span.
-- @column blocked_dur        Duration of blocking thread state before waking up.
-- @column blocked_state      Thread state ('D' or 'S') of blocked thread_state before waking up.
-- @column blocked_function   Kernel blocking function of thread state before waking up.
-- @column is_root            Whether the thread_executing_span is a root.
-- @column depth              Tree depth of thread executing span from the root.
CREATE PERFETTO TABLE experimental_thread_executing_span_graph AS
WITH roots AS (
SELECT
  start_id AS root_id,
  parent_id,
  start_id AS id,
  start_ts AS ts,
  end_ts - start_ts AS dur,
  utid,
  waker_utid,
  prev_end_dur AS blocked_dur,
  prev_end_state AS blocked_state,
  prev_blocked_function AS blocked_function,
  1 AS is_root,
  0 AS depth
FROM internal_wakeup_root
), chain AS (
  SELECT * FROM roots
  UNION ALL
  SELECT
    chain.root_id,
    graph.parent_id,
    graph.start_id AS id,
    graph.start_ts AS ts,
    graph.end_ts - graph.start_ts AS dur,
    graph.utid,
    graph.waker_utid,
    graph.prev_end_dur AS blocked_dur,
    graph.prev_end_state AS blocked_state,
    graph.prev_blocked_function AS blocked_function,
    0 AS is_root,
    chain.depth + 1 AS depth
  FROM internal_wakeup_graph graph
  JOIN chain ON chain.id = graph.parent_id
) SELECT chain.*, thread.upid FROM chain LEFT JOIN thread USING(utid);

-- It finds the MAX between the start of the critical span and the start
-- of the blocked region. This ensures that the critical path doesn't overlap
-- the preceding thread_executing_span before the blocked region.
CREATE PERFETTO FUNCTION internal_critical_path_start_ts(ts LONG, leaf_blocked_ts LONG)
RETURNS LONG AS SELECT MAX($ts, IFNULL($leaf_blocked_ts, $ts));

-- Thread executing span critical paths for all threads. For each thread, the critical path of
-- every sleeping thread state is computed and unioned with the thread executing spans on that thread.
-- The duration of a thread executing span in the critical path is the range between the start of the
-- thread_executing_span and the start of the next span in the critical path.
--
-- @column parent_id                        Id of thread_executing_span that directly woke |id|.
-- @column id                               Id of the first (runnable) thread state in thread_executing_span.
-- @column ts                               Timestamp of first thread_state in thread_executing_span.
-- @column dur                              Duration of thread_executing_span.
-- @column utid                             Utid of thread with thread_state.
-- @column depth                            Tree height from |critical_path_id|.
-- @column critical_path_id                 Id of thread executing span following the sleeping thread state for which the critical path is computed.
-- @column critical_path_blocked_dur        Critical path duration.
-- @column critical_path_blocked_state      Sleeping thread state in critical path.
-- @column critical_path_blocked_function   Kernel blocking function of the critical path.
CREATE PERFETTO TABLE experimental_thread_executing_span_critical_path
AS
WITH chain AS (
  SELECT
    parent_id,
    id,
    ts,
    dur,
    utid,
    depth,
    id AS critical_path_id,
    ts - blocked_dur AS critical_path_blocked_ts,
    blocked_dur AS critical_path_blocked_dur,
    blocked_state AS critical_path_blocked_state,
    blocked_function AS critical_path_blocked_function,
    utid AS critical_path_utid,
    upid AS critical_path_upid
  FROM experimental_thread_executing_span_graph graph
  UNION ALL
  SELECT
    graph.parent_id,
    graph.id,
    internal_critical_path_start_ts(graph.ts, chain.critical_path_blocked_ts) AS ts,
    MIN(internal_critical_path_start_ts(graph.ts, chain.critical_path_blocked_ts) + graph.dur, chain.ts)
      - internal_critical_path_start_ts(graph.ts, chain.critical_path_blocked_ts) AS dur,
    graph.utid,
    graph.depth,
    chain.critical_path_id,
    chain.critical_path_blocked_ts,
    chain.critical_path_blocked_dur,
    chain.critical_path_blocked_state,
    chain.critical_path_blocked_function,
    chain.critical_path_utid,
    chain.critical_path_upid
  FROM experimental_thread_executing_span_graph graph
  JOIN chain ON (chain.parent_id = graph.id AND (chain.ts > chain.critical_path_blocked_ts))
) SELECT * FROM chain;

CREATE VIEW internal_thread_executing_span_graph_thread_state_view
AS SELECT id AS thread_state_id, ts, dur, utid, state FROM thread_state;

CREATE VIRTUAL TABLE internal_internal_thread_executing_span_graph_thread_state_sp
USING
  SPAN_JOIN(experimental_thread_executing_span_graph PARTITIONED utid, internal_thread_executing_span_graph_thread_state_view PARTITIONED utid);

CREATE VIEW internal_thread_executing_span_graph_slice_view
AS SELECT slice_id, depth AS slice_depth, name AS slice_name, ts, dur, utid FROM experimental_slice_flattened;

CREATE VIRTUAL TABLE internal_internal_thread_executing_span_graph_slice_sp
USING
  SPAN_JOIN(internal_internal_thread_executing_span_graph_thread_state_sp PARTITIONED utid, internal_thread_executing_span_graph_slice_view PARTITIONED utid);

-- Critical path of thread_executing_spans 'span joined' with their thread states.
-- See |experimental_thread_executing_span_critical_path|.
--
-- @arg critical_path_utid INT              Thread utid to filter critical paths to.
-- @arg critical_path_upid INT              Process upid to filter critical paths to.
--
-- @column id                               Id of the first (runnable) thread state in thread_executing_span.
-- @column thread_state_id                  Id of thread_state in the critical path.
-- @column ts                               Timestamp of thread_state in the critical path.
-- @column dur                              Duration of thread_state in the critical path.
-- @column tid                              Tid of thread with thread_state.
-- @column pid                              Pid of process with thread_state.
-- @column utid                             Utid of thread with thread_state.
-- @column upid                             Upid of process with thread_state.
-- @column thread_name                      Name of thread with thread_state.
-- @column process_name                     Name of process with thread_state.
-- @column state                            Thread state of thread in the critical path.
-- @column blocked_function                 Blocked function of thread in the critical path.
-- @column depth                            Tree depth of thread_executing_span thread_state belongs to.
-- @column critical_path_utid               Thread Utid the critical path was filtered to.
-- @column critical_path_upid               Process Upid the critical path was filtered to.
CREATE PERFETTO FUNCTION experimental_thread_executing_span_critical_path_thread_states(critical_path_upid INT, critical_path_utid INT)
RETURNS TABLE(
  id INT,
  thread_state_id INT,
  ts LONG,
  dur LONG,
  utid INT,
  state STRING,
  blocked_function STRING,
  depth INT,
  critical_path_blocked_dur LONG,
  critical_path_blocked_state STRING,
  critical_path_blocked_function STRING,
  critical_path_utid INT,
  critical_path_upid INT
) AS
WITH
  span_starts AS (
    SELECT
      span.id,
      thread_state_id,
      MAX(thread_state.ts, span.ts) AS ts,
      span.ts + span.dur AS span_end_ts,
      thread_state.ts + thread_state.dur AS thread_state_end_ts,
      span.utid,
      thread_state.state,
      thread_state.blocked_function,
      span.depth,
      span.critical_path_blocked_dur,
      span.critical_path_blocked_state,
      span.critical_path_blocked_function,
      span.critical_path_utid,
      span.critical_path_upid
    FROM experimental_thread_executing_span_critical_path span
    JOIN internal_internal_thread_executing_span_graph_thread_state_sp thread_state
        USING(id)
    WHERE (($critical_path_utid IS NOT NULL AND span.critical_path_utid = $critical_path_utid) OR ($critical_path_utid IS NULL))
      AND (($critical_path_upid IS NOT NULL AND span.critical_path_upid = $critical_path_upid) OR ($critical_path_upid IS NULL))
  )
SELECT
  id,
  thread_state_id,
  ts,
  MIN(span_end_ts, thread_state_end_ts) - ts AS dur,
  utid,
  state,
  blocked_function,
  depth,
  critical_path_blocked_dur,
  critical_path_blocked_state,
  critical_path_blocked_function,
  critical_path_utid,
  critical_path_upid
FROM span_starts
WHERE MIN(span_end_ts, thread_state_end_ts) - ts > 0;

-- Critical path of thread_executing_spans 'span joined' with their slices.
-- See |experimental_thread_executing_span_critical_path|.
--
-- @arg critical_path_utid INT              Thread utid to filter critical paths to.
-- @arg critical_path_upid INT              Process upid to filter critical paths to.
--
-- @column id                               Id of the first (runnable) thread state in thread_executing_span.
-- @column thread_state_id                  Id of thread_state in the critical path.
-- @column slice_id                         Id of slice in the critical path.
-- @column ts                               Timestamp of slice in the critical path.
-- @column dur                              Duration of slice in the critical path.
-- @column tid                              Tid of thread that emitted the slice.
-- @column pid                              Pid of process that emitted the slice.
-- @column utid                             Utid of thread that emitted the slice.
-- @column upid                             Upid of process that emitted the slice.
-- @column thread_name                      Name of thread that emitted the slice.
-- @column process_name                     Name of process that emitted the slice.
-- @column slice_name                       Name of slice in the critical path.
-- @column slice_depth                      Depth of slice in its slice stack in the critical path.
-- @column depth                            Tree depth of thread_executing_span the slice belongs to.
-- @column critical_path_utid               Thread Utid the critical path was filtered to.
-- @column critical_path_upid               Process Upid the critical path was filtered to.
CREATE PERFETTO FUNCTION experimental_thread_executing_span_critical_path_slices(critical_path_upid INT, critical_path_utid INT)
RETURNS TABLE(
  id INT,
  thread_state_id INT,
  slice_id INT,
  ts LONG,
  dur LONG,
  utid INT,
  slice_name STRING,
  slice_depth INT,
  state STRING,
  blocked_function STRING,
  depth INT,
  critical_path_blocked_dur LONG,
  critical_path_blocked_state STRING,
  critical_path_blocked_function STRING,
  critical_path_utid INT,
  critical_path_upid INT
) AS
WITH
  span_start AS (
    SELECT
      span.id,
      thread_state_id,
      slice_id,
      MAX(slice.ts, span.ts) AS ts,
      span.ts + span.dur AS span_end_ts,
      slice.ts + slice.dur AS slice_end_ts,
      span.utid,
      slice_name,
      slice_depth,
      span.depth,
      slice.state,
      slice.blocked_function,
      span.critical_path_blocked_dur,
      span.critical_path_blocked_state,
      span.critical_path_blocked_function,
      span.critical_path_utid,
      span.critical_path_upid
    FROM experimental_thread_executing_span_critical_path span
    JOIN internal_internal_thread_executing_span_graph_slice_sp slice
        USING(id)
    WHERE (($critical_path_utid IS NOT NULL AND span.critical_path_utid = $critical_path_utid) OR ($critical_path_utid IS NULL))
      AND (($critical_path_upid IS NOT NULL AND span.critical_path_upid = $critical_path_upid) OR ($critical_path_upid IS NULL))
  ), slice AS MATERIALIZED (
  SELECT
    id,
    thread_state_id,
    slice_id,
    ts,
    MIN(span_end_ts, slice_end_ts) - ts AS dur,
    utid,
    slice_name,
    slice_depth,
    state,
    blocked_function,
    depth,
    critical_path_blocked_dur,
    critical_path_blocked_state,
    critical_path_blocked_function,
    critical_path_utid,
    critical_path_upid
    FROM span_start
   WHERE MIN(span_end_ts, slice_end_ts) - ts > 0
  )
  SELECT
    slice.id,
    slice.thread_state_id,
    anc.id AS slice_id,
    slice.ts,
    slice.dur,
    slice.utid,
    anc.name AS slice_name,
    anc.depth AS slice_depth,
    slice.state,
    slice.blocked_function,
    slice.depth,
    slice.critical_path_blocked_dur,
    slice.critical_path_blocked_state,
    slice.critical_path_blocked_function,
    slice.critical_path_utid,
    slice.critical_path_upid
  FROM slice
  JOIN ancestor_slice(slice_id) anc
  UNION ALL
  SELECT * FROM slice ORDER BY slice_depth;

-- Critical path stack of thread_executing_spans with the following entities in the critical path
-- stacked from top to bottom: process_name, thread_name, thread_state and slice stack.
--
-- @arg critical_path_utid INT              Thread utid to filter critical paths to.
-- @arg critical_path_upid INT              Process upid to filter critical paths to.
--
-- @column id                               Id of the first (runnable) thread state in thread_executing_span.
-- @column ts                               Timestamp of slice in the critical path.
-- @column dur                              Duration of slice in the critical path.
-- @column utid                             Utid of thread that emitted the slice.
-- @column depth                            Tree depth of thread_executing_span the thread_executing_span belongs to.
-- @column stack_depth                      Stack depth of the entitity in the debug track.
-- @column name                             Name of entity in the critical path (could be a process_name, thread_name, thread_state or slice name).
-- @column table_name                       Table name of entity in the critical path (could be either slice or thread_state).
-- @column critical_path_utid               Thread Utid the critical path was filtered to.
-- @column critical_path_upid               Process Upid the critical path was filtered to.
CREATE PERFETTO FUNCTION experimental_thread_executing_span_critical_path_stack(critical_path_upid INT, critical_path_utid INT)
RETURNS TABLE(
  id INT,
  ts LONG,
  dur LONG,
  utid INT,
  depth INT,
  stack_depth INT,
  name STRING,
  table_name STRING
  critical_path_utid INT,
  critical_path_upid INT
) AS
SELECT thread_state_id AS id, ts, dur, thread.utid, depth, -3 AS stack_depth, process.name, 'thread_state' AS table_name, critical_path_utid, critical_path_upid
FROM experimental_thread_executing_span_critical_path_thread_states($critical_path_upid, $critical_path_utid)
LEFT JOIN thread USING(utid)
LEFT JOIN process USING(upid)
UNION ALL
SELECT thread_state_id AS id, ts, dur, thread.utid, depth, -2 AS stack_depth, thread.name, 'thread_state' AS table_name, critical_path_utid, critical_path_upid
FROM experimental_thread_executing_span_critical_path_thread_states($critical_path_upid, $critical_path_utid)
JOIN thread USING(utid)
JOIN process USING(upid)
UNION ALL
SELECT thread_state_id AS id, ts, dur, utid, depth, -1 AS stack_depth, IIF(state = 'R+', 'R', state) AS name, 'thread_state' AS table_name, critical_path_utid, critical_path_upid
FROM experimental_thread_executing_span_critical_path_thread_states($critical_path_upid, $critical_path_utid)
UNION ALL
SELECT slice_id AS id, ts, dur, utid, depth, slice_depth AS stack_depth, slice_name AS name, 'slice' AS table_name, critical_path_utid, critical_path_upid
FROM experimental_thread_executing_span_critical_path_slices($critical_path_upid, $critical_path_utid);

-- Returns a DAG of the critical path stack between within a time interval.
-- Each node in the graph is an entity in the critical path stack.
--
-- @arg graph_title INT           Descriptive name for the graph.
-- @arg critical_path_utid INT    Thread utid to filter critical paths to.
-- @arg critical_path_upid INT    Process upid to filter critical paths to.
-- @arg ts LONG                   Timestamp of start of time range to filter critical paths to.
-- @arg dur LONG                  Duration of time range to filter critical paths to.
--
-- @ret pprof BYTES   Pprof of critical path stacks.
CREATE PERFETTO FUNCTION experimental_thread_executing_span_critical_path_graph(graph_title STRING, critical_path_upid INT, critical_path_utid INT, ts INT, dur INT)
RETURNS TABLE(pprof BYTES)
AS
WITH stack_starts AS (
SELECT MAX(ts, $ts) AS ts, MIN(ts + dur, $ts + $dur) AS end_ts, IIF(stack_depth = -2 AND name GLOB 'binder:*', 'binder', name) AS name, critical_path_utid, stack_depth
FROM experimental_thread_executing_span_critical_path_stack($critical_path_upid, $critical_path_utid)
WHERE (ts BETWEEN $ts AND $ts + $dur) OR ($ts BETWEEN ts AND ts + dur)
), stack AS MATERIALIZED (
SELECT ts, IIF(MAX(stack_depth) OVER(PARTITION BY critical_path_utid, ts) = stack_depth, end_ts - ts, 0) AS dur, name, critical_path_utid, stack_depth FROM stack_starts
), graph AS (
    SELECT $dur AS dur, CAT_STACKS($graph_title) AS stack
  ), parent AS (
    SELECT cr.ts, cr.dur, cr.name, cr.critical_path_utid, cr.stack_depth, CAT_STACKS(graph.stack, cr.name) AS stack
    FROM stack cr, graph
    WHERE stack_depth = -3
    UNION ALL
    SELECT
      child.ts,
      child.dur,
      child.name,
      child.critical_path_utid,
      child.stack_depth,
      CAT_STACKS(stack, child.name) AS stack
    FROM stack child
    JOIN parent
      ON
        parent.critical_path_utid = child.critical_path_utid
        AND parent.ts = child.ts
        AND child.stack_depth = parent.stack_depth + 1
  ), stacks AS (
    SELECT dur, stack FROM parent
  )
  SELECT EXPERIMENTAL_PROFILE(stack, 'duration', 'ns', dur) AS pprof FROM stacks;
