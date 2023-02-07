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

-- All sched_span starts.
-- A 'sched_span' is a thread_state span starting with a runnable slice
-- until the next runnable slice that is woken up by a thread in the
-- same process.
--
-- @column id                 Id of first thread state in sched_span.
-- @column ts                 Timestamp of first thread_state in sched_span.
-- @column dur                Duration of first thread_state in sched_span.
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
CREATE VIEW internal_span_starts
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
INNER JOIN thread
  ON thread.utid = thread_state.utid
INNER JOIN process
    ON process.upid = thread.upid
LEFT JOIN thread waker_thread
  ON waker_thread.utid = thread_state.waker_utid
LEFT JOIN process waker_process
    ON waker_process.upid = waker_thread.upid
WHERE thread_state.waker_utid IS NOT NULL;

--  wakeup_ranges on a thread agnostic of whether the wakeup was from the same process
--
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
CREATE VIEW internal_wakeup_ranges
  AS
WITH
  spans AS (
    SELECT
      spans.id AS start_id,
      spans.ts AS start_ts,
      spans.dur AS start_dur,
      LEAD(spans.id) OVER (PARTITION BY spans.utid ORDER BY spans.ts) AS end_id,
      LEAD(spans.ts) OVER (PARTITION BY spans.utid ORDER BY spans.ts) AS end_ts,
      LEAD(spans.dur) OVER (PARTITION BY spans.utid ORDER BY spans.ts) AS end_dur,
      spans.utid,
      spans.upid,
      spans.thread_name,
      spans.process_name,
      spans.waker_utid,
      spans.waker_upid,
      spans.waker_thread_name,
      spans.waker_process_name
    FROM internal_span_starts spans
  )
SELECT
  spans.start_id,
  spans.start_ts,
  spans.start_dur,
  spans.end_id,
  IIF(spans.end_ts, spans.end_ts, trace_bounds.end_ts) AS end_ts,
  IIF(spans.end_dur, spans.end_dur, 0) AS end_dur,
  spans.utid,
  spans.upid,
  spans.thread_name,
  spans.process_name,
  spans.waker_utid,
  spans.waker_upid,
  spans.waker_thread_name,
  spans.waker_process_name
FROM spans, trace_bounds;

-- All sched_span starts with their 'ends'.
--
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
CREATE VIEW internal_span_ranges
  AS
WITH
  spans AS (
    SELECT
      spans.id AS start_id,
      spans.ts AS start_ts,
      spans.dur AS start_dur,
      LEAD(spans.id) OVER (PARTITION BY spans.utid ORDER BY spans.ts) AS end_id,
      LEAD(spans.ts) OVER (PARTITION BY spans.utid ORDER BY spans.ts) AS end_ts,
      LEAD(spans.dur) OVER (PARTITION BY spans.utid ORDER BY spans.ts) AS end_dur,
      spans.utid,
      spans.upid,
      spans.thread_name,
      spans.process_name,
      spans.waker_utid,
      spans.waker_upid,
      spans.waker_thread_name,
      spans.waker_process_name
    FROM internal_span_starts spans
    WHERE spans.upid = spans.waker_upid
  )
SELECT
  spans.start_id,
  spans.start_ts,
  spans.start_dur,
  spans.end_id,
  IIF(spans.end_ts, spans.end_ts, trace_bounds.end_ts) AS end_ts,
  IIF(spans.end_dur, spans.end_dur, 0) AS end_dur,
  spans.utid,
  spans.upid,
  spans.thread_name,
  spans.process_name,
  spans.waker_utid,
  spans.waker_upid,
  spans.waker_thread_name,
  spans.waker_process_name
FROM spans, trace_bounds
WHERE spans.upid = spans.waker_upid;

-- sched_spans with and without parents
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of sched_span that was woken
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
CREATE VIEW internal_span_chain_with_missing_parents
AS
WITH spans AS (SELECT * FROM internal_span_ranges)
SELECT parent.start_id AS parent_id, child.*
FROM spans child
LEFT JOIN spans parent
  ON (
    (parent.utid = child.waker_utid AND child.start_ts BETWEEN parent.start_ts AND parent.end_ts));

-- sched_spans without parents
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of sched_span that was woken
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
CREATE VIEW internal_span_chain_with_fixed_parents
AS
SELECT
  parent.start_id AS parent_id,
  child.start_id,
  child.start_ts,
  child.start_dur,
  child.end_id,
  child.end_ts,
  child.end_dur,
  child.utid,
  child.upid,
  child.thread_name,
  child.process_name,
  child.waker_utid,
  child.waker_upid,
  child.waker_thread_name,
  child.waker_process_name
FROM (SELECT * FROM internal_span_chain_with_missing_parents WHERE parent_id IS NULL) child
LEFT JOIN internal_wakeup_ranges parent
  ON (
    (parent.utid = child.waker_utid AND child.start_ts BETWEEN parent.start_ts AND parent.end_ts));


-- All sched_spans with after fixing missing parents
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of sched_span that was woken
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
CREATE TABLE internal_span_chain
AS
SELECT * FROM internal_span_chain_with_missing_parents WHERE parent_id IS NOT NULL
UNION ALL
SELECT * FROM internal_span_chain_with_fixed_parents;

-- All sched_spans that were recursively woken by |root_id|, all sched_spans in trace
-- if root_id IS NULL, empty results if no matching thread_state id found.
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column depth              Tree depth from |root_id|
-- @column root_id            Thread state id used to start the recursion. Helpful for SQL JOINs
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_DESCENDANTS(root_id INT)',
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
    depth INT,
    root_id INT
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
    depth,
    root_id) AS (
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
      0 AS depth,
      $root_id AS root_id
    FROM internal_span_chain
    WHERE ($root_id IS NOT NULL AND start_id = $root_id) OR ($root_id IS NULL AND parent_id IS NULL)
    UNION
    SELECT
      internal_span_chain.parent_id,
      internal_span_chain.start_id,
      internal_span_chain.start_ts,
      internal_span_chain.start_dur,
      internal_span_chain.end_id,
      internal_span_chain.end_ts,
      internal_span_chain.end_dur,
      internal_span_chain.utid,
      internal_span_chain.upid,
      internal_span_chain.thread_name,
      internal_span_chain.process_name,
      internal_span_chain.waker_utid,
      internal_span_chain.waker_upid,
      internal_span_chain.waker_thread_name,
      internal_span_chain.waker_process_name,
      chain.depth + 1 AS depth,
      $root_id AS root_id
    FROM internal_span_chain
    JOIN chain
    WHERE chain.start_id = internal_span_chain.parent_id
  )
  SELECT * FROM chain
  '
);

-- All sched_spans that are ancestors of |leaf_id|
--
-- @arg leaf_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column height             Tree height from |leaf_id|
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_ANCESTORS(leaf_id INT)',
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
    FROM internal_span_chain
    WHERE start_id = $leaf_id
    UNION
    SELECT
      internal_span_chain.parent_id,
      internal_span_chain.start_id,
      internal_span_chain.start_ts,
      internal_span_chain.start_dur,
      internal_span_chain.end_id,
      internal_span_chain.end_ts,
      internal_span_chain.end_dur,
      internal_span_chain.utid,
      internal_span_chain.upid,
      internal_span_chain.thread_name,
      internal_span_chain.process_name,
      internal_span_chain.waker_utid,
      internal_span_chain.waker_upid,
      internal_span_chain.waker_thread_name,
      internal_span_chain.waker_process_name,
      chain.height + 1 AS height
    FROM internal_span_chain
    JOIN chain
    WHERE chain.parent_id = internal_span_chain.start_id
  )
  SELECT * FROM chain
  '
);

-- All sched_spans that are common ancestors of leaf_id1 and leaf_id2
--
-- @arg leaf_id1 INT          Thread state id of one leaf to find common ancestors
-- @arg leaf_id2 INT          Thread state id of another leaf to find common ancestors
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column start_dur          Duration of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column end_dur            Duration of first thread_state in the 'next' sched_span, 0
--                            if there's no other sched_span after this
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_COMMON_ANCESTORS(leaf_id2 INT, leaf_id1 INT)',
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
    waker_process_name STRING
  ',
  '
WITH
  ancestors1 AS (
  SELECT * FROM SCHED_SPAN_ANCESTORS($leaf_id1)
  ),
  ancestors2 AS (
  SELECT * FROM SCHED_SPAN_ANCESTORS($leaf_id2)
  )
SELECT
  spans.parent_id,
  spans.start_id,
  spans.start_ts,
  spans.start_dur,
  spans.end_id,
  spans.end_ts,
  spans.end_dur,
  spans.utid,
  spans.upid,
  spans.thread_name,
  spans.process_name,
  spans.waker_utid,
  spans.waker_upid,
  spans.waker_thread_name,
  spans.waker_process_name
FROM ancestors1 spans
INNER JOIN ancestors2
  ON
    spans.start_id = ancestors2.start_id;
  '
);

-- All sched_spans that were recursively woken by |root_id|, with their containing
-- thread_states
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column id                 Id of contained thread_state in sched_span
-- @column ts                 Timestamp of contained thread_state in sched_span
-- @column dur                Dur of contained thread_state in sched_span
-- @column state              Actual thread_state of contained thread_state in sched_span
-- @column blocked_function   Kernel blocked_function of contained thread_state in sched_span
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column depth              Tree depth from |root_id|
-- @column root_id            Thread state id used to start the recursion. Helpful for SQL JOINs
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_THREAD_STATES(root_id INT)',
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
    depth INT,
    root_id INT
  ',
  '
WITH
  spans AS (
  SELECT * FROM SCHED_SPAN_DESCENDANTS($root_id)
  )
SELECT
  spans.parent_id,
  spans.start_id,
  spans.start_ts,
  spans.end_id,
  spans.end_ts,
  thread_state.id,
  thread_state.state,
  thread_state.blocked_function,
  thread_state.ts,
  thread_state.dur,
  spans.utid,
  spans.upid,
  spans.thread_name,
  spans.process_name,
  spans.waker_utid,
  spans.waker_upid,
  spans.waker_thread_name,
  spans.waker_process_name,
  spans.depth,
  spans.root_id
FROM thread_state
INNER JOIN spans
  ON
    spans.utid = thread_state.utid
    AND thread_state.ts BETWEEN spans.start_ts AND spans.end_ts - 1
WHERE thread_state.dur > 0;
  '
);

-- Aggregated thread_states per sched_span for sched_spans that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column state              Actual thread_state used to aggregate thread_states in sched_span
-- @column dur                Sum of dur of contained thread_states for |state| in sched_span
-- @column count              Count of contained thread_states per thread_state in sched_span
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column depth              Tree depth from |root_id|
-- @column root_id            Thread state id used to start the recursion. Helpful for SQL JOINs
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_AGGREGATED_THREAD_STATES(root_id INT)',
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
    depth INT,
    root_id INT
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
  depth,
  root_id
FROM SCHED_SPAN_THREAD_STATES($root_id)
GROUP BY start_id, state
  '
);

-- Aggregated blocked_functions per sched_span for sched_spans that were recursively woken by
-- |root_id|
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column blocked_function   Kernel blocked_function used to aggregate thread_states in
--                            sched_span
-- @column dur                Sum of dur of contained thread_states for |blocked_function| in
--                            sched_span
-- @column count              Count of contained thread_states per |blocked_function| in
--                            sched_span
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column depth              Tree depth from |root_id|
-- @column root_id            Thread state id used to start the recursion. Helpful for SQL JOINs
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_AGGREGATED_BLOCKED_FUNCTIONS(root_id INT)',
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
    depth INT,
    root_id INT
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
  depth,
  root_id
FROM SCHED_SPAN_THREAD_STATES($root_id)
WHERE blocked_function IS NOT NULL
GROUP BY start_id, blocked_function
  '
);

-- Gets the sched_span id a slice belongs to
--
-- @arg slice_id INT        Id of the slice to get the sched_span id for
-- @ret INT                 sched_span id
SELECT
  CREATE_FUNCTION(
    'SCHED_SPAN_ID(slice_id INT)',
    'INT',
    '
SELECT MAX(thread_state.id) AS sched_span_id
FROM slice
INNER JOIN thread_track
  ON thread_track.id = slice.track_id
INNER JOIN thread_state
  USING (utid)
WHERE
  (state = "R") AND waker_utid IS NOT NULL AND (thread_state.ts < slice.ts) AND slice.id = $slice_id
  '
);

-- All sched_spans that were recursively woken by |root_id|, with their containing
-- slices
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column start_id           Id of first thread state in sched_span.
-- @column start_ts           Timestamp of first thread_state in sched_span.
-- @column end_id             Id of first thread state in the 'next' sched_span, NULL if there's
--                            no other sched_span after this
-- @column end_ts             Timestamp of first thread_state in the 'next' sched_span,
--                            trace_bounds.end_ts if there's no other sched_span after this
-- @column slice_id           Id of contained slice in sched_span
-- @column slice_name         Name of contained slice in sched_span
-- @column slice_ts           Timestamp of contained slice in sched_span
-- @column slice_dur          Dur of contained slice in sched_span
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column depth              Tree depth from |root_id|
-- @column root_id            Thread state id used to start the recursion. Helpful for SQL JOINs
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_SLICES(root_id INT)',
  '
    parent_id INT,
    start_id INT,
    start_ts LONG,
    end_id INT,
    end_ts LONG,
    slice_id INT,
    slice_name STRING,
    slice_ts LONG,
    slice_dur LONG,
    utid INT,
    upid INT,
    thread_name STRING,
    process_name STRING,
    waker_utid INT,
    waker_upid INT,
    waker_thread_name STRING,
    waker_process_name STRING,
    depth INT,
    root_id INT
  ',
  '
WITH
  spans AS (
  SELECT * FROM SCHED_SPAN_DESCENDANTS($root_id)
  )
SELECT
  spans.parent_id,
  spans.start_id,
  spans.start_ts,
  spans.end_id,
  spans.end_ts,
  slice.id AS slice_id,
  slice.name AS slice_name,
  slice.ts AS slice_ts,
  slice.dur AS slice_dur,
  spans.utid,
  spans.upid,
  spans.thread_name,
  spans.process_name,
  spans.waker_utid,
  spans.waker_upid,
  spans.waker_thread_name,
  spans.waker_process_name,
  spans.depth,
  spans.root_id
FROM slice
INNER JOIN thread_track ON thread_track.id = slice.track_id
INNER JOIN spans
  ON
    spans.utid = thread_track.utid
    AND slice.ts BETWEEN spans.start_ts AND spans.end_ts - 1
WHERE slice.dur > 0;
  '
);
