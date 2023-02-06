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

-- A 'sched_wakeup' is thread_state span starting with a runnable slice
-- until the next runnable slice that's woken up by a process (as opposed
-- to an interrupt). Note that within a 'sched_wakeup' we can have sleep
-- spans blocked on an interrupt.

--
-- Finds all runnable states that are woken up by a process.

-- On older versions of Android (<U). We don't have IRQ context information,
-- so this table will be empty and no sched_wakeups will be found.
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
   AND thread_state.irq_context = 0;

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
WHERE dur != -1 AND (state = 'S' OR state = 'D');

--
-- Finds all pairs of S[n-1]-R[n] where R is woken by a process context.
-- This is achieved by joining the |internal_runnable_state|.ts with the |internal_sleep_state|.|ts + dur|.
--
-- With the S-R pairs of a thread, we can re-align to [R-S) intervals with LEADS and LAGS.
--
-- Given the following thread_states on a thread:
-- S0__|R0__Running0___|S1__|R1__Running1___|S2__|R2__Running2__S2|.
--
-- We have 3 sched_wakeups: [R0, S0), [R1, S1), [R2, S2).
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
CREATE TABLE internal_wakeup
AS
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
  LEAD(s.ts, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS end_ts,
  LEAD(s.dur, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS end_dur,
  LEAD(s.state, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS end_state,
  LEAD(s.blocked_function, 1) OVER (PARTITION BY r.utid ORDER BY r.ts) AS blocked_function
FROM internal_runnable_state r
JOIN internal_sleep_state s
  ON s.utid = r.utid AND s.ts + s.dur = r.ts;

-- Improves performance of |internal_wakeup_chain| computation.
CREATE
  INDEX internal_wakeup_idx
ON internal_wakeup(waker_utid, start_ts);

--
-- Builds the parent-child chain from all sched_wakeups. The parent is the waker and
-- child is the wakee.
--
-- Note that this doesn't include the roots. We'll compute the roots below.
CREATE VIEW internal_wakeup_chain
AS
SELECT parent.start_id AS parent_id, child.*
FROM internal_wakeup child
JOIN internal_wakeup parent
  ON (
    parent.utid = child.waker_utid
    AND child.start_ts >= parent.start_ts
    AND child.start_ts < parent.end_ts);

--
-- Finds the roots of the |internal_wakeup_chain|.
CREATE VIEW internal_wakeup_root
AS
WITH
  internal_wakeup_root_parent_id AS (
    SELECT DISTINCT p.parent_id
    FROM internal_wakeup_chain p
    LEFT JOIN internal_wakeup_chain c
      ON p.parent_id = c.start_id
    WHERE c.start_id IS NULL
  )
SELECT NULL AS parent_id, internal_wakeup.*
FROM internal_wakeup
JOIN internal_wakeup_root_parent_id
  ON internal_wakeup_root_parent_id.parent_id = internal_wakeup.start_id;

--
-- Merges the roots and the rest of the chain.
CREATE TABLE internal_wakeup_graph
AS
SELECT * FROM internal_wakeup_chain
UNION ALL
SELECT * FROM internal_wakeup_root;

-- sched_wakeup graph of all wakeups across all processes.
--
-- @column parent_id          Id of sched_wakeup that directly woke |id|
-- @column id                 Id of the first (runnable) thread state in sched_wakeup.
-- @column ts                 Timestamp of first thread_state in sched_wakeup.
-- @column dur                Duration of sched_wakeup.
-- @column tid                Tid of thread with thread_state.
-- @column pid                Pid of process with thread_state.
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_tid          Tid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_pid          Pid of process that woke the first thread_state in sched_wakeup.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column blocked_dur        Duration of blocking thread state before waking up.
-- @column blocked_state      Thread state ('D' or 'S') of blocked thread_state before waking up.
-- @column blocked_function   Kernel blocking function of thread state before waking up.
CREATE TABLE experimental_sched_wakeup_graph
AS
SELECT
  graph.parent_id,
  graph.start_id AS id,
  graph.start_ts AS ts,
  graph.end_ts - graph.start_ts AS dur,
  thread.tid,
  process.pid,
  graph.utid,
  process.upid,
  thread.name AS thread_name,
  process.name AS process_name,
  waker_thread.tid AS waker_tid,
  waker_process.pid AS waker_pid,
  graph.waker_utid,
  waker_process.upid AS waker_upid,
  waker_thread.name AS waker_thread_name,
  waker_process.name AS waker_process_name,
  graph.prev_end_dur AS blocked_dur,
  graph.prev_end_state AS blocked_state,
  graph.prev_blocked_function AS blocked_function
FROM internal_wakeup_graph graph
JOIN thread
  ON thread.utid = graph.utid
JOIN process
  ON process.upid = thread.upid
JOIN thread waker_thread
  ON waker_thread.utid = graph.waker_utid
JOIN process waker_process
  ON waker_process.upid = waker_thread.upid;

CREATE
  INDEX experimental_sched_wakeup_graph_idx
  ON experimental_sched_wakeup_graph(id);

-- All sched_wakeups that were recursively woken by |root_id|, all sched_wakeups in trace
-- if root_id IS NULL, empty results if no matching thread_state id found.
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column id                 Id of the first (runnable) thread state in sched_wakeup.
-- @column ts                 Timestamp of first thread_state in sched_wakeup.
-- @column dur                Duration of sched_wakeup.
-- @column tid                Tid of thread with thread_state.
-- @column pid                Pid of process with thread_state.
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_tid          Tid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_pid          Pid of process that woke the first thread_state in sched_wakeup.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column blocked_dur        Duration of blocking thread state before waking up.
-- @column blocked_state      Thread state ('D' or 'S') of blocked thread_state before waking up.
-- @column blocked_function   Kernel blocking function of thread state before waking up.
-- @column depth              Tree depth from |root_id|
-- @column root_id            Thread state id used to start the recursion. Helpful for SQL JOINs
SELECT CREATE_VIEW_FUNCTION(
  'EXPERIMENTAL_SCHED_WAKEUP_DESCENDANTS(root_id INT)',
  '
    parent_id LONG,
    id LONG,
    ts LONG,
    dur LONG,
    tid INT,
    pid INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_tid INT,
    waker_pid INT,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    blocked_dur LONG,
    blocked_state STRING,
    blocked_function STRING,
    depth INT,
    root_id INT
  ',
  '
  WITH chain AS (
    SELECT
      *,
      0 AS depth,
      id AS root_id
    FROM experimental_sched_wakeup_graph
    WHERE ($root_id IS NOT NULL AND id = $root_id) OR ($root_id IS NULL AND parent_id IS NULL)
    UNION ALL
    SELECT
      graph.*,
      chain.depth + 1 AS depth,
      chain.root_id
    FROM experimental_sched_wakeup_graph graph
    JOIN chain ON chain.id = graph.parent_id
  )
  SELECT * FROM chain
  '
);

-- All sched_wakeups that are ancestors of |leaf_id|
--
-- @arg leaf_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |id|
-- @column id                 Id of the first (runnable) thread state in sched_wakeup.
-- @column ts                 Timestamp of first thread_state in sched_wakeup.
-- @column dur                Duration of sched_wakeup.
-- @column tid                Tid of thread with thread_state.
-- @column pid                Pid of process with thread_state.
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_tid          Tid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_pid          Pid of process that woke the first thread_state in sched_wakeup.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column blocked_dur        Duration of blocking thread state before waking up.
-- @column blocked_state      Thread state ('D' or 'S') of blocked thread_state before waking up.
-- @column blocked_function   Kernel blocking function of thread state before waking up.
-- @column height             Tree height from |leaf_id|
SELECT CREATE_VIEW_FUNCTION(
  'EXPERIMENTAL_SCHED_WAKEUP_ANCESTORS(leaf_id INT)',
  '
    parent_id LONG,
    id LONG,
    ts LONG,
    dur LONG,
    tid INT,
    pid INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_tid INT,
    waker_pid INT,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    blocked_dur LONG,
    blocked_state STRING,
    blocked_function STRING,
    height INT
  ',
  '
  WITH leaf AS (
  SELECT
      *
    FROM experimental_sched_wakeup_graph
    WHERE id = $leaf_id
  ),
  chain AS (
    SELECT
      *,
      0 AS height
    FROM experimental_sched_wakeup_graph
    WHERE id = $leaf_id
    UNION ALL
    SELECT
      graph.*,
      chain.height + 1 AS height
    FROM experimental_sched_wakeup_graph graph, leaf
    JOIN chain ON chain.parent_id = graph.id AND (chain.ts - chain.blocked_dur) >= (leaf.ts - leaf.blocked_dur)
  )
  SELECT * FROM chain
  '
);

-- Gets the sched_wakeup id a thread_state belongs to
--
-- @arg thread_state_id INT   Id of the thread_state to get the sched_wakeup id for
-- @ret INT                   sched_wakeup id
SELECT
  CREATE_FUNCTION(
    'EXPERIMENTAL_SCHED_WAKEUP_ID_FROM_THREAD_STATE_ID(thread_state_id INT)',
    'INT',
    '
    WITH
      t AS (
        SELECT
          ts,
          utid
        FROM thread_state
        WHERE id = $thread_state_id
      ),
      x AS (
        SELECT FIRST_VALUE(start_id) OVER (ORDER BY start_ts DESC) AS sched_wakeup_id
        FROM internal_wakeup w, t
        WHERE t.utid = w.utid AND t.ts >= w.start_ts
        LIMIT 1
      )
    SELECT sched_wakeup_id FROM x;
  '
);
