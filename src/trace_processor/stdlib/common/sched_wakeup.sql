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

-- All sched_wakeup starts.
-- A 'sched_wakeup' is a thread_state span starting with a runnable slice
-- until the next runnable slice that is woken up by a thread in the
-- same process.
--
-- @column id                 Id of first thread state in sched_wakeup.
-- @column ts                 Timestamp of first thread_state in sched_wakeup.
-- @column dur                Duration of first thread_state in sched_wakeup.
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
CREATE VIEW wakeup_starts
  AS
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread.utid,
  process.upid,
  thread.name AS thread_name,
  process.name AS process_name,
  waker_thread.utid AS waker_utid,
  waker_process.upid AS waker_upid,
  waker_thread.name AS waker_thread_name,
  waker_process.name AS waker_process_name
FROM thread_state
INNER JOIN thread waker_thread
  ON waker_thread.utid = thread_state.waker_utid
INNER JOIN process waker_process
  ON waker_process.upid = waker_thread.upid
INNER JOIN thread
  ON thread.utid = thread_state.utid
INNER JOIN process
  ON process.upid = thread.upid;

-- All sched_wakeup starts with their 'ends'.
--
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column start_dur          Duration of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_wakeup, 0
--                            if there's no other sched_wakeup after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
CREATE VIEW wakeup_ranges
  AS
WITH
  wakeups AS (
    SELECT
      wakeups.id AS start_id,
      wakeups.ts AS start_ts,
      wakeups.dur AS start_dur,
      LEAD(wakeups.id) OVER (PARTITION BY wakeups.utid ORDER BY wakeups.ts) AS end_id,
      LEAD(wakeups.ts) OVER (PARTITION BY wakeups.utid ORDER BY wakeups.ts) AS end_ts,
      LEAD(wakeups.dur) OVER (PARTITION BY wakeups.utid ORDER BY wakeups.ts) AS end_dur,
      wakeups.utid,
      wakeups.upid,
      wakeups.thread_name,
      wakeups.process_name,
      wakeups.waker_utid,
      wakeups.waker_upid,
      wakeups.waker_thread_name,
      wakeups.waker_process_name
    FROM wakeup_starts wakeups
    WHERE
  (thread_name GLOB 'binder:*'
  AND NOT (waker_thread_name GLOB 'binder:*' AND wakeups.upid = wakeups.waker_upid))
       OR (thread_name NOT GLOB 'binder:*' AND wakeups.upid = wakeups.waker_upid)
  )
SELECT
  wakeups.start_id,
  wakeups.start_ts,
  wakeups.start_dur,
  wakeups.end_id,
  IIF(wakeups.end_ts, wakeups.end_ts, trace_bounds.end_ts) AS end_ts,
  IIF(wakeups.end_dur, wakeups.end_dur, 0) AS end_dur,
  wakeups.utid,
  wakeups.upid,
  wakeups.thread_name,
  wakeups.process_name,
  wakeups.waker_utid,
  wakeups.waker_upid,
  wakeups.waker_thread_name,
  wakeups.waker_process_name
FROM wakeups, trace_bounds
WHERE wakeups.upid = wakeups.waker_upid;

-- All sched_wakeups in trace
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of sched_wakeup that was woken
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column start_dur          Duration of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_wakeup, 0
--                            if there's no other sched_wakeup after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
CREATE TEMP TABLE wakeup_chain
AS
WITH wakeups AS (SELECT * FROM wakeup_ranges)
SELECT parent.start_id AS parent_id, child.*
FROM wakeups child, trace_bounds
LEFT JOIN wakeups parent
  ON (
    (parent.utid = child.waker_utid AND child.start_ts BETWEEN parent.start_ts AND parent.end_ts));

-- All sched_wakeups that were recursively woken by |root_id|, all sched_wakeups in trace
-- if root_id IS NULL, empty results if no matching thread_state id found.
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column start_dur          Duration of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_wakeup, 0
--                            if there's no other sched_wakeup after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column depth              Tree depth from |root_id|
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_WAKEUP_DESCENDANTS(root_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    start_dur LONG,
    end_id INT,
    end_ts LONG,
    end_dur LONG,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    depth INT
  ',
  '
  WITH RECURSIVE
  chain(
    parent_id,
    start_id,
    start_ts,
    start_dur,
    end_id,
    end_ts,
    end_dur,
    utid,
    upid,
    thread_name,
    process_name,
    waker_utid,
    waker_upid,
    waker_thread_name,
    waker_process_name,
    depth) AS (
    SELECT
      parent_id,
      start_id,
      start_ts,
      start_dur,
      end_id,
      end_ts,
      end_dur,
      utid,
      upid,
      thread_name,
      process_name,
      waker_utid,
      waker_upid,
      waker_thread_name,
      waker_process_name,
      0 AS depth
    FROM wakeup_chain
    WHERE ($root_id IS NOT NULL AND start_id = $root_id) OR ($root_id IS NULL AND parent_id IS NULL)
    UNION
    SELECT
      wakeup_chain.parent_id,
      wakeup_chain.start_id,
      wakeup_chain.start_ts,
      wakeup_chain.start_dur,
      wakeup_chain.end_id,
      wakeup_chain.end_ts,
      wakeup_chain.end_dur,
      wakeup_chain.utid,
      wakeup_chain.upid,
      wakeup_chain.thread_name,
      wakeup_chain.process_name,
      wakeup_chain.waker_utid,
      wakeup_chain.waker_upid,
      wakeup_chain.waker_thread_name,
      wakeup_chain.waker_process_name,
      chain.depth + 1 AS depth
    FROM wakeup_chain
    JOIN chain
    WHERE chain.start_id = wakeup_chain.parent_id
  )
  SELECT * FROM chain
  '
);

-- All sched_wakeups that are ancestors of |leaf_id|
--
-- @arg leaf_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column start_dur          Duration of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_wakeup, 0
--                            if there's no other sched_wakeup after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column height             Tree height from |leaf_id|
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_WAKEUP_ANCESTORS(leaf_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    start_dur LONG,
    end_id INT,
    end_ts LONG,
    end_dur LONG,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    height INT
  ',
  '
  WITH RECURSIVE
  chain(
    parent_id,
    start_id,
    start_ts,
    start_dur,
    end_id,
    end_ts,
    end_dur,
    utid,
    upid,
    thread_name,
    process_name,
    waker_utid,
    waker_upid,
    waker_thread_name,
    waker_process_name,
    height) AS (
    SELECT
      parent_id,
      start_id,
      start_ts,
      start_dur,
      end_id,
      end_ts,
      end_dur,
      utid,
      upid,
      thread_name,
      process_name,
      waker_utid,
      waker_upid,
      waker_thread_name,
      waker_process_name,
      0 AS height
    FROM wakeup_chain
    WHERE start_id = $leaf_id
    UNION
    SELECT
      wakeup_chain.parent_id,
      wakeup_chain.start_id,
      wakeup_chain.start_ts,
      wakeup_chain.start_dur,
      wakeup_chain.end_id,
      wakeup_chain.end_ts,
      wakeup_chain.end_dur,
      wakeup_chain.utid,
      wakeup_chain.upid,
      wakeup_chain.thread_name,
      wakeup_chain.process_name,
      wakeup_chain.waker_utid,
      wakeup_chain.waker_upid,
      wakeup_chain.waker_thread_name,
      wakeup_chain.waker_process_name,
      chain.height + 1 AS height
    FROM wakeup_chain
    JOIN chain
    WHERE chain.parent_id = wakeup_chain.start_id
  )
  SELECT * FROM chain
  '
);

-- All sched_wakeups that were recursively woken by |root_id|, with their containing
-- thread_states
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column id                 Id of contained thread_state in sched_wakeup
-- @column ts                 Timestamp of contained thread_state in sched_wakeup
-- @column dur                Dur of contained thread_state in sched_wakeup
-- @column state              Actual thread_state of contained thread_state in sched_wakeup
-- @column blocked_function   Kernel blocked_function of contained thread_state in sched_wakeup
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column depth              Tree depth from |root_id|
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_WAKEUP_THREAD_STATES(root_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    end_id INT,
    end_ts LONG,
    id INT,
    state STRING,
    blocked_function STRING,
    ts LONG,
    dur LONG,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    depth INT
  ',
  '
WITH
  wakeups AS (
  SELECT * FROM SCHED_WAKEUP_DESCENDANTS($root_id)
  )
SELECT
  wakeups.parent_id,
  wakeups.start_id,
  wakeups.start_ts,
  wakeups.end_id,
  wakeups.end_ts,
  thread_state.id,
  thread_state.state,
  thread_state.blocked_function,
  thread_state.ts,
  thread_state.dur,
  wakeups.utid,
  wakeups.upid,
  wakeups.thread_name,
  wakeups.process_name,
  wakeups.waker_utid,
  wakeups.waker_upid,
  wakeups.waker_thread_name,
  wakeups.waker_process_name,
  wakeups.depth
FROM thread_state
INNER JOIN wakeups
  ON
    wakeups.utid = thread_state.utid
    AND thread_state.ts BETWEEN wakeups.start_ts AND wakeups.end_ts - 1
WHERE thread_state.dur > 0;
  '
);

-- Aggregated thread_states per sched_wakeup for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column state              Actual thread_state used to aggregate thread_states in sched_wakeup
-- @column dur                Sum of dur of contained thread_states for |state| in sched_wakeup
-- @column count              Count of contained thread_states per thread_state in sched_wakeup
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column depth              Tree depth from |root_id|
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_THREAD_STATES(root_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    end_id INT,
    end_ts LONG,
    state STRING,
    dur LONG,
    count INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    depth INT
  ',
  '
SELECT
  parent_id,
  start_id,
  start_ts,
  end_id,
  end_ts,
  state,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  utid,
  upid,
  thread_name,
  process_name,
  waker_utid,
  waker_upid,
  waker_thread_name,
  waker_process_name,
  depth
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY start_id, state
  '
);

-- Aggregated blocked_functions per sched_wakeup for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column blocked_function   Kernel blocked_function used to aggregate thread_states in
--                            sched_wakeup
-- @column dur                Sum of dur of contained thread_states for |blocked_function| in
--                            sched_wakeup
-- @column count              Count of contained thread_states per |blocked_function| in
--                            sched_wakeup
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column depth              Tree depth from |root_id|
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_BLOCKED_FUNCTIONS(root_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    end_id LONG,
    end_ts LONG,
    blocked_function STRING,
    dur LONG,
    count INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    depth INT
  ',
  '
SELECT
  parent_id,
  start_id,
  start_ts,
  end_id,
  end_ts,
  blocked_function,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  utid,
  upid,
  thread_name,
  process_name,
  waker_utid,
  waker_upid,
  waker_thread_name,
  waker_process_name,
  depth
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
WHERE blocked_function IS NOT NULL
GROUP BY start_id, blocked_function
  '
);

--
-- Aggregated thread_states per sched_wakeup for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column state              Actual thread_state used to aggregate thread_states in sched_wakeup
-- @column dur                Sum of dur of contained thread_states for |state| in sched_wakeup
-- @column count              Count of contained thread_states per thread_state in sched_wakeup
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column depth              Tree depth from |root_id|
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_THREAD_STATES(root_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    end_id INT,
    end_ts LONG,
    state STRING,
    dur LONG,
    count INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    depth INT
  ',
  '
SELECT
  parent_id,
  start_id,
  start_ts,
  end_id,
  end_ts,
  state,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  utid,
  upid,
  thread_name,
  process_name,
  waker_utid,
  waker_upid,
  waker_thread_name,
  waker_process_name,
  depth
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY start_id, state
  '
);

-- Aggregated blocked_functions per sched_wakeup for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_wakeup that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_wakeup.
-- @column start_ts           Timestamp of first thread_state in sched_wakeup.
-- @column end_id             Id of first thread state in the 'next' sched_wakeup, NULL if there's
--                            no other sched_wakeup after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_wakeup,
--                            trace_bounds.end_ts if there's no other sched_wakeup after this
-- @column blocked_function   Kernel blocked_function used to aggregate thread_states in
--                            sched_wakeup
-- @column dur                Sum of dur of contained thread_states for |blocked_function| in
--                            sched_wakeup
-- @column count              Count of contained thread_states per |blocked_function| in
--                            sched_wakeup
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_wakeup.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_wakeup.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_wakeup.
-- @column waker_process_name Name of process that woke the first thread_state in sched_wakeup.
-- @column depth              Tree depth from |root_id|
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_BLOCKED_FUNCTIONS(root_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    end_id LONG,
    end_ts LONG,
    blocked_function STRING,
    dur LONG,
    count INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    depth INT
  ',
  '
SELECT
  parent_id,
  start_id,
  start_ts,
  end_id,
  end_ts,
  blocked_function,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  utid,
  upid,
  thread_name,
  process_name,
  waker_utid,
  waker_upid,
  waker_thread_name,
  waker_process_name,
  depth
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
WHERE blocked_function IS NOT NULL
GROUP BY start_id, blocked_function
  '
);

-- Aggregated thread_states per utid for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column state              Actual thread_state used to aggregate thread_states in thread
-- @column dur                Sum of dur of contained thread_states for |state| in thread
-- @column count              Count of contained thread_states per thread_state in thread
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_THREAD_STATES_BY_UTID(root_id INT)',
  '
    state STRING,
    dur LONG,
    count INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING
  ',
  '
SELECT
  state,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  utid,
  upid,
  thread_name,
  process_name
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY utid, state
  '
);

-- Aggregated blocked_functions per utid for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column blocked_function   Kernel blocked function used to aggregate thread_states in thread
-- @column dur                Sum of dur of contained thread_states for |state| in thread
-- @column count              Count of contained thread_states per thread_state in thread
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_BLOCKED_FUNCTIONS_BY_UTID(root_id INT)',
  '
    blocked_function STRING,
    dur LONG,
    count INT,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING
  ',
  '
SELECT
  blocked_function,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  utid,
  upid,
  thread_name,
  process_name
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY utid, blocked_function
  '
);

-- Aggregated thread_states per upid for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column state              Actual thread_state used to aggregate thread_states in process
-- @column dur                Sum of dur of contained thread_states for |state| in process
-- @column count              Count of contained thread_states per thread_state in process
-- @column upid               Upid of process with thread_state.
-- @column process_name       Name of process with thread_state.
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_THREAD_STATES_BY_UPID(root_id INT)',
  '
    state STRING,
    dur LONG,
    count INT,
    upid INT,
    process_name STRING
  ',
  '
SELECT
  state,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  upid,
  process_name
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY upid, state
  '
);

-- Aggregated blocked_functions per upid for sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column blocked_function   Kernel blocked function used to aggregate thread_states in process
-- @column dur                Sum of dur of contained thread_states for |state| in process
-- @column count              Count of contained thread_states per thread_state in process
-- @column upid               Upid of process with thread_state.
-- @column process_name       Name of process with thread_state.
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_BLOCKED_FUNCTIONS_BY_UPID(root_id INT)',
  '
    blocked_function STRING,
    dur LONG,
    count INT,
    upid INT,
    process_name STRING
  ',
  '
SELECT
  blocked_function,
  SUM(dur) AS dur,
  COUNT(dur) AS count,
  upid,
  process_name
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY upid, blocked_function
  '
);


-- Aggregated thread_states for all sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column state              Actual thread_state used to aggregate thread_states in trace
-- @column dur                Sum of dur of contained thread_states for |state| in trace
-- @column count              Count of contained thread_states per thread_state in trace
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_THREAD_STATES_BY_TRACE(root_id INT)',
  '
    state STRING,
    dur LONG,
    count INT
  ',
  '
SELECT
  state,
  SUM(dur) AS dur,
  COUNT(dur) AS count
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY state
  '
);

-- Aggregated blocked_functions for all sched_wakeups that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column blocked_function   Kernel blocked function used to aggregate thread_states in trace
-- @column dur                Sum of dur of contained thread_states for |state| in trace
-- @column count              Count of contained thread_states per thread_state in trace
SELECT CREATE_VIEW_FUNCTION(
  'AGGREGATE_SCHED_WAKEUP_BLOCKED_FUNCTIONS_BY_TRACE(root_id INT)',
  '
    blocked_function STRING,
    dur LONG,
    count INT
  ',
  '
SELECT
  blocked_function,
  SUM(dur) AS dur,
  COUNT(dur) AS count
FROM SCHED_WAKEUP_THREAD_STATES($root_id)
GROUP BY blocked_function
  '
);


-- Gets the sched_wakeup id a slice belongs to
--
-- @arg slice_id INT        Id of the slice to get the sched_wakeup id for
-- @ret INT                 sched_wakeup id
SELECT
  CREATE_FUNCTION(
    'SCHED_WAKEUP_ID(slice_id INT)',
    'INT',
    '
SELECT MAX(thread_state.id) AS sched_wakeup_id
FROM slice
INNER JOIN thread_track
  ON thread_track.id = slice.track_id
INNER JOIN thread_state
  USING (utid)
WHERE
  (state = "R") AND waker_utid IS NOT NULL AND (thread_state.ts < slice.ts) AND slice.id = $slice_id
  '
);
