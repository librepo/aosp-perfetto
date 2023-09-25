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

INCLUDE PERFETTO MODULE experimental.flat_slices;

-- Create a table which joins the thread state across the flattened slices.
CREATE VIRTUAL TABLE internal_experimental_span_joined_thread USING
  SPAN_LEFT_JOIN(thread_state PARTITIONED utid, experimental_slice_flattened PARTITIONED utid);

-- Get the thread state breakdown of a flattened slice from it's slice id.
-- This table pivoted and summed for better visualization and aggragation.
-- The concept of a "flat slice" is to take the data in the slice table and
-- remove all notion of nesting. For more information, read the description
-- of experimental_slice_flattened.
--
-- @arg slice_id LONG         Id of the slice of interest.
--
-- @column ts                 Id of a slice.
-- @column dur                Name of the slice
-- @column utid               Time (ns) spent in Uninterruptible Sleep (non-IO)
-- @column depth              Time (ns) spent in Uninterruptible Sleep (IO)
-- @column name               Time (ns) spent in Runnable
-- @column slice_id           Time (ns) spent in Sleeping
-- @column track_id           Time (ns) spent in Stopped
-- @column cpu                Time (ns) spent in Exit (Zombie)
-- @column state              Time (ns) spent in Task Dead
-- @column io_wait            Time (ns) spent in Wake Kill
-- @column blocked_function   Time (ns) spent in Waking
-- @column waker_utid         Time (ns) spent in Parked
-- @column irq_context        Time (ns) spent in No Load
CREATE PERFETTO FUNCTION experimental_get_flattened_thread_state(
  slice_id LONG, utid LONG)
RETURNS
  TABLE(
    ts LONG,
    dur LONG,
    utid LONG,
    depth LONG,
    name STRING,
    slice_id LONG,
    track_id LONG,
    cpu INT,
    state STRING,
    io_wait INT,
    blocked_function STRING,
    waker_utid LONG,
    irq_context LONG)
AS
WITH
  interesting_slice AS (
    SELECT ts, dur, slice.track_id AS track_id
    FROM slice
    JOIN thread_track
      ON slice.track_id = thread_track.id
    JOIN thread
      USING (utid)
    WHERE
      (($slice_id IS NOT NULL AND slice.id = $slice_id) OR ($slice_id IS NULL))
      AND (($utid IS NOT NULL AND utid = $utid) OR ($utid IS NULL))
  )
SELECT
  ts,
  dur,
  utid,
  depth,
  name,
  slice_id,
  track_id,
  cpu,
  state,
  io_wait,
  blocked_function,
  waker_utid,
  irq_context
FROM internal_experimental_span_joined_thread
WHERE
  track_id = (SELECT track_id FROM interesting_slice)
  AND ts >= (SELECT ts FROM interesting_slice)
  AND ts < (SELECT ts + dur FROM interesting_slice);

-- Get the thread state breakdown of a flattened slice from slice id.
-- This table pivoted and summed for better visualization and aggragation.
-- The concept of a "flat slice" is to take the data in the slice table and
-- remove all notion of nesting. For more information, read the description
-- of experimental_slice_flattened.
--
-- @arg slice_id LONG                  Id of the slice of interest.
--
-- @column slice_id                    Id of a slice.
-- @column slice_name                  Name of the slice
-- @column Uninterruptible_Sleep_nonIO Time (ns) spent in Uninterruptible Sleep (non-IO)
-- @column Uninterruptible_Sleep_IO    Time (ns) spent in Uninterruptible Sleep (IO)
-- @column Runnable                    Time (ns) spent in Runnable
-- @column Sleeping                    Time (ns) spent in Sleeping
-- @column Stopped                     Time (ns) spent in Stopped
-- @column Traced                      Time (ns) spent in Traced
-- @column Exit_Dead                   Time (ns) spent in Exit (Dead)
-- @column Exit_Zombie                 Time (ns) spent in Exit (Zombie)
-- @column Task_Dead                   Time (ns) spent in Task Dead
-- @column Wake_Kill                   Time (ns) spent in Wake Kill
-- @column Waking                      Time (ns) spent in Waking
-- @column Parked                      Time (ns) spent in Parked
-- @column No_Load                     Time (ns) spent in No Load
-- @column Runnable_Preempted          Time (ns) spent in Runnable (Preempted)
-- @column Running                     Time (ns) spent in Running
-- @column Idle                        Time (ns) spent in Idle
-- @column dur                         Total duration of the slice
-- @column depth                       Depth of the slice in Perfetto
CREATE PERFETTO FUNCTION experimental_get_flattened_thread_state_aggregated(
  slice_id LONG, utid LONG)
RETURNS
  TABLE(
    slice_id LONG,
    slice_name STRING,
    Uninterruptible_Sleep_nonIO LONG,
    Uninterruptible_Sleep_IO LONG,
    Runnable LONG,
    Sleeping LONG,
    Stopped LONG,
    Traced LONG,
    Exit_Dead LONG,
    Exit_Zombie LONG,
    Task_Dead LONG,
    Wake_Kill LONG,
    Waking LONG,
    Parked LONG,
    No_Load LONG,
    Runnable_Preempted LONG,
    Running LONG,
    Idle LONG,
    dur LONG,
    depth LONG)
AS
WITH
  final_table AS (
    SELECT *
    FROM experimental_get_flattened_thread_state($slice_id, $utid)
  )
SELECT
  fs.slice_id,
  fs.name AS slice_name,
  SUM(CASE WHEN fs.state = 'D' AND io_wait = 0 THEN fs.dur END)
    Uninterruptible_Sleep_nonIO,
  SUM(CASE WHEN fs.state = 'D' AND io_wait = 1 THEN fs.dur END)
    Uninterruptible_Sleep_IO,
  SUM(CASE WHEN fs.state = 'R' THEN fs.dur END) Runnable,
  SUM(CASE WHEN fs.state = 'S' THEN fs.dur END) Sleeping,
  SUM(CASE WHEN fs.state = 'T' THEN fs.dur END) Stopped,
  SUM(CASE WHEN fs.state = 't' THEN fs.dur END) Traced,
  SUM(CASE WHEN fs.state = 'X' THEN fs.dur END) Exit_Dead,
  SUM(CASE WHEN fs.state = 'Z' THEN fs.dur END) Exit_Zombie,
  SUM(CASE WHEN fs.state = 'x' THEN fs.dur END) Task_Dead,
  SUM(CASE WHEN fs.state = 'K' THEN fs.dur END) Wake_Kill,
  SUM(CASE WHEN fs.state = 'W' THEN fs.dur END) Waking,
  SUM(CASE WHEN fs.state = 'P' THEN fs.dur END) Parked,
  SUM(CASE WHEN fs.state = 'N' THEN fs.dur END) No_Load,
  SUM(CASE WHEN fs.state = 'R+' THEN fs.dur END) Runnable_Preempted,
  SUM(CASE WHEN fs.state = 'Running' THEN fs.dur END) Running,
  SUM(CASE WHEN fs.state = 'I' THEN fs.dur END) Idle,
  SUM(fs.dur) dur,
  fs.depth
FROM final_table fs
GROUP BY fs.slice_id;

CREATE PERFETTO FUNCTION experimental_flat_thread_states(utid INT, ts LONG, dur LONG)
RETURNS
  TABLE(
    thread_state_id INT,
    slice_id INT,
    ts LONG,
    dur LONG,
    utid INT,
    state STRING,
    blocked_function STRING,
    slice_name STRING,
    slice_depth INT) AS
WITH
  span_starts AS (
    SELECT
      id AS thread_state_id,
      slice_id,
      MAX(ts, $ts) AS ts,
      MIN(ts + dur, $ts + $dur) AS end_ts,
      utid,
      state,
      blocked_function,
      name AS slice_name,
      depth AS slice_depth
    FROM internal_experimental_span_joined_thread span
    WHERE utid = $utid AND ((ts BETWEEN $ts AND $ts + $dur) OR ($ts BETWEEN ts AND ts + dur))
  ) SELECT
      thread_state_id,
      slice_id,
      ts,
      end_ts - ts AS dur,
      utid,
      state,
      blocked_function,
      slice_name,
      slice_depth
    FROM span_starts;

-- Thread states 'span joined' with their slices.
--
-- @arg utid INT              Thread utid to filter paths to.
-- @arg ts LONG               Timestamp.
-- @arg dur LONG              Duration.
--
-- @column thread_state_id    Id of thread_state in the path.
-- @column slice_id           Id of slice in the path.
-- @column ts                 Timestamp of slice in the path.
-- @column dur                Duration of slice in the path.
-- @column utid               Utid of thread that emitted the slice.
-- @column state              Thread state.
-- @column blocked_function   Kernel blocked function.
-- @column slice_name         Name of slice in the path.
-- @column slice_depth        Depth of slice in its slice stack in the path.
CREATE PERFETTO FUNCTION experimental_thread_state_slices(utid INT, ts LONG, dur LONG)
RETURNS
  TABLE(
    thread_state_id INT,
    slice_id INT,
    ts LONG,
    dur LONG,
    utid INT,
    state STRING,
    blocked_function STRING,
    slice_name STRING,
    slice_depth INT) AS
WITH span AS MATERIALIZED (
    SELECT * FROM experimental_flat_thread_states($utid, $ts, $dur)
  )
SELECT
  thread_state_id,
  anc.id AS slice_id,
  span.ts,
  span.dur,
  utid,
  state,
  blocked_function,
  anc.name AS slice_name,
  anc.depth AS slice_depth
FROM span
JOIN ancestor_slice(slice_id) anc
UNION ALL
SELECT * FROM span ORDER BY slice_depth;

-- path stack of thread_executing_spans with the following entities in the path
-- stacked from top to bottom: process_name, thread_name, thread_state and slice stack.
--
-- @arg_path_utid INT              Thread utid to filter paths to.
-- @arg_path_upid INT              Process upid to filter paths to.
--
-- @column id                               Id of the thread_state or slice in the thread_executing_span.
-- @column ts                               Timestamp of slice in the path.
-- @column dur                              Duration of slice in the path.
-- @column utid                             Utid of thread that emitted the slice.
-- @column depth                            Tree depth of thread_executing_span the thread_executing_span belongs to.
-- @column stack_depth                      Stack depth of the entitity in the debug track.
-- @column name                             Name of entity in the path (could be a process_name, thread_name, thread_state or slice name).
-- @column table_name                       Table name of entity in the path (could be either slice or thread_state).
-- @column_path_utid               Thread Utid the path was filtered to.
-- @column_path_upid               Process Upid the path was filtered to.
CREATE PERFETTO FUNCTION experimental_thread_state_slice_stack(utid INT, ts LONG, dur LONG)
RETURNS TABLE(
  id INT,
  ts LONG,
  dur LONG,
  utid INT,
  stack_depth INT,
  name STRING,
  table_name STRING
) AS
SELECT thread_state_id AS id, ts, dur, utid, -3 AS stack_depth, state AS name, 'thread_state' AS table_name
FROM experimental_flat_thread_states($utid, $ts, $dur)
UNION ALL
SELECT thread_state_id AS id, ts, dur, thread.utid, -2 AS stack_depth, process.name, 'thread_state' AS table_name
FROM experimental_flat_thread_states($utid, $ts, $dur)
LEFT JOIN thread USING(utid)
LEFT JOIN process USING(upid)
UNION ALL
SELECT thread_state_id AS id, ts, dur, thread.utid, -1 AS stack_depth, thread.name, 'thread_state' AS table_name
FROM experimental_flat_thread_states($utid, $ts, $dur)
JOIN thread USING(utid)
JOIN process USING(upid)
UNION ALL
SELECT slice_id AS id, ts, dur, utid, slice_depth AS stack_depth, slice_name AS name, 'slice' AS table_name
FROM experimental_thread_state_slices($utid, $ts, $dur);

-- Returns pa DAG of the path stack between within a time interval.
-- Each node in the graph is an entity in the path stack.
--
-- @arg graph_title INT           Descriptive name for the graph.
-- @arg utid INT                  Thread utid to filter paths to.
-- @arg ts LONG                   Timestamp of start of time range to filter paths to.
-- @arg dur LONG                  Duration of time range to filter paths to.
--
-- @ret pprof BYTES   Pprof of path stacks.
CREATE PERFETTO FUNCTION experimental_thread_state_slice_graph(graph_title STRING, utid INT, ts LONG, dur LONG)
RETURNS TABLE(pprof BYTES)
AS
WITH stack AS MATERIALIZED (
    SELECT ts, dur - IFNULL(LEAD(dur) OVER(PARTITION BY utid, ts ORDER BY stack_depth), 0) AS dur, name, utid, stack_depth
    FROM experimental_thread_state_slice_stack($utid, $ts, $dur)
),
graph AS (
    SELECT CAT_STACKS($graph_title) AS stack
  ), parent AS (
    SELECT cr.ts, cr.dur, cr.name, cr.utid, cr.stack_depth, CAT_STACKS(graph.stack, cr.name) AS stack
    FROM stack cr, graph
    WHERE stack_depth = -3
    UNION ALL
    SELECT
      child.ts,
      child.dur,
      child.name,
      child.utid,
      child.stack_depth,
      CAT_STACKS(stack, child.name) AS stack
    FROM stack child
    JOIN parent
      ON
        parent.utid = child.utid
        AND parent.ts = child.ts
        AND child.stack_depth = parent.stack_depth + 1
  ), stacks AS (
    SELECT dur, stack FROM parent
  )
  SELECT EXPERIMENTAL_PROFILE(stack, 'duration', 'ns', dur) AS pprof FROM stacks;
