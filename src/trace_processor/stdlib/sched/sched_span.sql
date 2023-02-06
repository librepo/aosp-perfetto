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

CREATE TABLE internal_runnable_state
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

CREATE TABLE internal_sleep_state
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

CREATE TABLE internal_wakeup
AS
SELECT
  s.utid AS s_utid,
  r.utid AS r_utid,
  s.id AS s_id,
  r.id AS r_id,
  s.ts AS s_ts,
  r.ts AS r_ts,
  s.dur AS s_dur,
  r.dur AS r_dur,
  s.state AS s_state,
  s.blocked_function AS s_blocked_function,
  r.state AS r_state,
  r.waker_utid
FROM internal_runnable_state r
JOIN internal_sleep_state s
  ON s.ts + s.dur = r.ts;

CREATE TABLE internal_wakeup_pair_raw
AS
SELECT
  LAG(r_id, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS prev_start_id,
  LAG(r_ts, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS prev_start_ts,
  LAG(r_dur, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS prev_start_dur,
  LAG(r_state, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS prev_start_state,
  s_id AS prev_end_id,
  s_ts AS prev_end_ts,
  s_dur AS prev_end_dur,
  s_state AS prev_end_state,
  s_blocked_function AS prev_blocked_function,
  r_id AS start_id,
  r_ts AS start_ts,
  r_dur AS start_dur,
  r_state AS start_state,
  r_utid AS utid,
  waker_utid,
  LEAD(s_id, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS end_id,
  LEAD(s_ts, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS end_ts,
  LEAD(s_dur, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS end_dur,
  LEAD(s_state, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS end_state,
  LEAD(s_blocked_function, 1) OVER (PARTITION BY r_utid ORDER BY r_ts) AS blocked_function
FROM internal_wakeup
WHERE s_utid = r_utid;

CREATE TABLE internal_wakeup_pair_with_slice
  AS
SELECT DISTINCT
  w.*,
  FIRST_VALUE(s.id) OVER (PARTITION BY w.start_id ORDER BY s.dur) AS slice_id,
  FIRST_VALUE(s.name) OVER (PARTITION BY w.start_id ORDER BY s.dur) AS slice_name,
  FIRST_VALUE(s.depth) OVER (PARTITION BY w.start_id ORDER BY s.dur) AS slice_depth,
  FIRST_VALUE(s.dur) OVER (PARTITION BY w.start_id ORDER BY s.dur) AS slice_dur,
  FIRST_VALUE(s.ts) OVER (PARTITION BY w.start_id ORDER BY s.dur) AS slice_ts,
  FIRST_VALUE(s.track_id) OVER (PARTITION BY w.start_id ORDER BY s.dur) AS track_id
FROM internal_wakeup_pair_raw w
JOIN thread_track
  USING (utid)
JOIN slice s
  ON
    thread_track.utid = w.utid
    AND thread_track.id = s.track_id
    AND (s.ts BETWEEN w.prev_start_ts AND w.prev_end_ts)
    AND (s.ts + s.dur BETWEEN w.start_ts AND w.end_ts);

CREATE TABLE internal_wakeup_pair_without_slice
AS
WITH
  x AS (
    SELECT start_id FROM internal_wakeup_pair_raw
    EXCEPT
    SELECT start_id FROM internal_wakeup_pair_with_slice
  )
SELECT
  internal_wakeup_pair_raw.*,
  NULL AS slice_id,
  NULL AS slice_name,
  NULL AS slice_depth,
  NULL AS slice_dur,
  NULL AS slice_ts,
  NULL AS track_id
FROM x
JOIN internal_wakeup_pair_raw
  USING (start_id);

CREATE TABLE internal_wakeup_pair
AS
SELECT * FROM internal_wakeup_pair_with_slice
UNION ALL
SELECT * FROM internal_wakeup_pair_without_slice;

CREATE
  INDEX internal_wakeup_pair_idx
ON internal_wakeup_pair(waker_utid, start_ts);

CREATE TABLE internal_wakeup_chain
AS
SELECT parent.start_id AS parent_id, child.*
FROM internal_wakeup_pair child
JOIN internal_wakeup_pair parent
  ON (
    parent.utid = child.waker_utid
    AND child.start_ts >= parent.start_ts
    AND child.start_ts < parent.end_ts);

CREATE TABLE internal_wakeup_root_parent_id
AS
SELECT DISTINCT parent_id FROM internal_wakeup_chain
EXCEPT
SELECT DISTINCT p.parent_id FROM internal_wakeup_chain p JOIN internal_wakeup_chain c ON p.parent_id = c.start_id;

CREATE TABLE internal_wakeup_root
AS
SELECT NULL AS parent_id, internal_wakeup_pair.*
FROM internal_wakeup_pair
JOIN internal_wakeup_root_parent_id
  ON internal_wakeup_root_parent_id.parent_id = internal_wakeup_pair.start_id;

CREATE TABLE internal_wakeup_graph
AS
SELECT * FROM internal_wakeup_chain
UNION ALL
SELECT * FROM internal_wakeup_root;

CREATE TABLE internal_wakeup_graph_annotated
AS
SELECT
  internal_wakeup_graph.*,
  thread.tid,
  thread.name AS thread_name,
  process.name AS process_name,
  process.upid,
  process.pid,
  waker_thread.tid AS waker_tid,
  waker_thread.name AS waker_thread_name,
  waker_process.name AS waker_process_name,
  waker_process.upid AS waker_upid,
  waker_process.pid AS waker_pid
FROM internal_wakeup_graph
JOIN thread
  ON thread.utid = internal_wakeup_graph.utid
JOIN process
  ON process.upid = thread.upid
JOIN thread waker_thread
  ON waker_thread.utid = internal_wakeup_graph.waker_utid
JOIN process waker_process
  ON waker_process.upid = waker_thread.upid;

CREATE
  INDEX internal_wakeup_graph_annotated_idx
ON internal_wakeup_graph_annotated(parent_id);

-- All sched_spans that were recursively woken by |root_id|, all sched_spans in trace
-- if root_id IS NULL, empty results if no matching thread_state id found.
--
-- @arg root_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column id                 Id of the first (runnable) thread state in sched_span.
-- @column ts                 Timestamp of first thread_state in sched_span.
-- @column dur                Duration of sched_span.
-- @column tid                Tid of thread with thread_state.
-- @column pid                Pid of process with thread_state.
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_tid          Tid of thread that woke the first thread_state in sched_span.
-- @column waker_pid          Pid of process that woke the first thread_state in sched_span.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column blocked_dur        Duration of blocking thread state before waking up.
-- @column blocked_state      Thread state ('D' or 'S') of blocked thread_state before waking up.
-- @column blocked_function   Kernel blocking function of thread state before waking up.
-- @column slice_name         Slice name of shortest slice covering the blocked duration.
-- @column slice_ts           Timestamp of start of shortest slice covering the blocked duration.
-- @column slice_dur          Duration of shortest slice covering the blocked duration.
-- @column track_id           Track id of shortest slice covering the blocked duration.
-- @column depth              Tree depth from |root_id|
-- @column root_id            Thread state id used to start the recursion. Helpful for SQL JOINs
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_DESCENDANTS(root_id INT)',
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
    blocked_dur INT,
    blocked_state STRING,
    blocked_function STRING,
    slice_name STRING,
    slice_ts LONG,
    slice_dur LONG,
    track_id LONG,
    depth INT,
    root_id INT
  ',
  '
  WITH chain AS (
    SELECT
      parent_id,
      start_id AS id,
      start_ts AS ts,
      end_ts - start_ts AS dur,
      tid,
      pid,
      utid,
      upid,
      thread_name,
      process_name,
      waker_tid,
      waker_pid,
      waker_utid,
      waker_upid,
      waker_thread_name,
      waker_process_name,
      prev_end_dur AS blocked_dur,
      prev_end_state AS blocked_state,
      prev_blocked_function AS blocked_function,
      slice_name,
      slice_ts,
      slice_dur,
      track_id,
      0 AS depth,
      $root_id AS root_id
    FROM internal_wakeup_graph_annotated
    WHERE (($root_id IS NOT NULL AND start_id = $root_id) OR ($root_id IS NULL AND parent_id IS NULL))
    UNION ALL
    SELECT
      graph.parent_id,
      graph.start_id AS id,
      graph.start_ts AS ts,
      graph.end_ts - graph.start_ts AS dur,
      graph.tid,
      graph.pid,
      graph.utid,
      graph.upid,
      graph.thread_name,
      graph.process_name,
      graph.waker_tid,
      graph.waker_pid,
      graph.waker_utid,
      graph.waker_upid,
      graph.waker_thread_name,
      graph.waker_process_name,
      graph.prev_end_dur AS blocked_dur,
      graph.prev_end_state AS blocked_state,
      graph.prev_blocked_function AS blocked_function,
      graph.slice_name,
      graph.slice_ts,
      graph.slice_dur,
      graph.track_id,
      chain.depth + 1 AS depth,
      $root_id AS root_id
    FROM internal_wakeup_graph_annotated graph
    JOIN chain
    WHERE chain.id = graph.parent_id
  )
  SELECT * FROM chain
  '
);

-- All sched_spans that are ancestors of |leaf_id|
--
-- @arg leaf_id INT           Thread state id to start recursion
--
-- @column parent_id          Id of sched_span that directly woke |start_id|
-- @column id                 Id of the first (runnable) thread state in sched_span.
-- @column ts                 Timestamp of first thread_state in sched_span.
-- @column dur                Duration of sched_span.
-- @column tid                Tid of thread with thread_state.
-- @column pid                Pid of process with thread_state.
-- @column utid               Utid of thread with thread_state.
-- @column upid               Upid of process with thread_state.
-- @column thread_name        Name of thread with thread_state.
-- @column process_name       Name of process with thread_state.
-- @column waker_tid          Tid of thread that woke the first thread_state in sched_span.
-- @column waker_pid          Pid of process that woke the first thread_state in sched_span.
-- @column waker_utid         Utid of thread that woke the first thread_state in sched_span.
-- @column waker_upid         Upid of process that woke the first thread_state in sched_span.
-- @column waker_thread_name  Name of thread that woke the first thread_state in sched_span.
-- @column waker_process_name Name of process that woke the first thread_state in sched_span.
-- @column blocked_dur        Duration of blocking thread state before waking up.
-- @column blocked_state      Thread state ('D' or 'S') of blocked thread_state before waking up.
-- @column blocked_function   Kernel blocking function of thread state before waking up.
-- @column slice_name         Slice name of shortest slice covering the blocked duration.
-- @column slice_ts           Timestamp of start of shortest slice covering the blocked duration.
-- @column slice_dur          Duration of shortest slice covering the blocked duration.
-- @column track_id           Track id of shortest slice covering the blocked duration.
-- @column height             Tree height from |leaf_id|
SELECT CREATE_VIEW_FUNCTION(
  'SCHED_SPAN_ANCESTORS(leaf_id INT)',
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
    blocked_dur INT,
    blocked_state STRING,
    blocked_function STRING,
    slice_name STRING,
    slice_ts LONG,
    slice_dur LONG,
    track_id LONG,
    height INT
  ',
  '
  WITH chain AS (
    SELECT
      parent_id,
      start_id AS id,
      start_ts AS ts,
      end_ts - start_ts AS dur,
      tid,
      pid,
      utid,
      upid,
      thread_name,
      process_name,
      waker_tid,
      waker_pid,
      waker_utid,
      waker_upid,
      waker_thread_name,
      waker_process_name,
      prev_end_dur AS blocked_dur,
      prev_end_state AS blocked_state,
      prev_blocked_function AS blocked_function,
      slice_name,
      slice_ts,
      slice_dur,
      track_id,
      0 AS height
    FROM internal_wakeup_graph_annotated
    WHERE start_id = $leaf_id
    UNION ALL
    SELECT
      graph.parent_id,
      graph.start_id AS id,
      graph.start_ts AS ts,
      graph.end_ts - graph.start_ts AS dur,
      graph.tid,
      graph.pid,
      graph.utid,
      graph.upid,
      graph.thread_name,
      graph.process_name,
      graph.waker_tid,
      graph.waker_pid,
      graph.waker_utid,
      graph.waker_upid,
      graph.waker_thread_name,
      graph.waker_process_name,
      graph.prev_end_dur AS blocked_dur,
      graph.prev_end_state AS blocked_state,
      graph.prev_blocked_function AS blocked_function,
      graph.slice_name,
      graph.slice_ts,
      graph.slice_dur,
      graph.track_id,
      chain.height + 1 AS height
    FROM internal_wakeup_graph_annotated graph
    JOIN chain
    WHERE chain.parent_id = graph.start_id
  )
  SELECT * FROM chain
  '
);

-- Gets the sched_span id a slice belongs to
--
-- @arg slice_id INT        Id of the slice to get the sched_span id for
-- @ret INT                 sched_span id
SELECT
  CREATE_FUNCTION(
    'SCHED_SPAN_ID_FROM_SLICE_ID(slice_id INT)',
    'INT',
    '
WITH s AS (
SELECT
  slice.ts,
  thread_track.utid
FROM slice
JOIN thread_track
  ON thread_track.id = slice.track_id
WHERE slice.id = $slice_id),
x AS (
SELECT FIRST_VALUE(start_id) OVER (ORDER BY start_ts DESC) AS sched_span_id FROM internal_wakeup_pair w, s
WHERE s.utid = w.utid AND s.ts >= w.start_ts LIMIT 1
) SELECT sched_span_id FROM x;
  '
);

-- Gets the sched_span id a thread_state belongs to
--
-- @arg slice_id INT        Id of the slice to get the sched_span id for
-- @ret INT                 sched_span id
SELECT
  CREATE_FUNCTION(
    'SCHED_SPAN_ID_FROM_THREAD_STATE_ID(thread_state_id INT)',
    'INT',
    '
WITH t AS (
SELECT
  ts,
  utid
FROM thread_state
WHERE id = $thread_state_id),
x AS (
SELECT FIRST_VALUE(start_id) OVER (ORDER BY start_ts DESC) AS sched_span_id FROM internal_wakeup_pair w, t
WHERE t.utid = w.utid AND t.ts >= w.start_ts LIMIT 1
) SELECT sched_span_id FROM x;
  '
);
