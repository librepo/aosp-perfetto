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

INCLUDE PERFETTO MODULE android.binder;
INCLUDE PERFETTO MODULE android.monitor_contention;

CREATE PERFETTO VIEW internal_binder_client
AS
SELECT
  client_ts AS ts,
  client_dur AS dur,
  binder_reply_id,
  client_utid AS utid,
  aidl_name,
  client_process,
  client_thread,
  server_process
FROM android_binder_txns;

CREATE VIEW internal_binder_server
AS
SELECT server_ts AS ts, server_dur AS dur, binder_reply_id FROM android_binder_txns;

CREATE VIRTUAL TABLE internal_binder_partition
USING
  SPAN_LEFT_JOIN(
    internal_binder_client PARTITIONED binder_reply_id, internal_binder_server PARTITIONED binder_reply_id);

CREATE PERFETTO VIEW internal_contention_node
AS
  SELECT
  id,
  parent_id,
  ts,
  dur,
  process_name,
  binder_reply_id,
  blocked_utid,
  blocking_utid,
  short_blocked_method,
  short_blocking_method,
  blocked_thread_name,
  blocking_thread_name
FROM android_monitor_contention_chain
GROUP BY id, parent_id;

CREATE PERFETTO VIEW internal_contention_in_binder_node
AS
SELECT * FROM internal_contention_node WHERE binder_reply_id IS NOT NULL;

CREATE VIRTUAL TABLE internal_contention_in_binder_partition
USING
  SPAN_LEFT_JOIN(
    internal_binder_partition PARTITIONED binder_reply_id, internal_contention_in_binder_node PARTITIONED binder_reply_id);

CREATE PERFETTO VIEW internal_contention_in_binder_graph
AS
WITH
  contention AS MATERIALIZED (
    SELECT * FROM internal_contention_node
  ),
  graph AS (
    SELECT
      id,
      parent_id,
      utid,
      process_name,
      binder_reply_id,
      short_blocked_method,
      short_blocking_method,
      blocked_thread_name,
      blocking_thread_name,
      blocked_utid,
      blocking_utid,
      ts,
      dur,
      5 AS depth
    FROM internal_contention_in_binder_partition
    WHERE id IS NOT NULL
    UNION ALL
    SELECT
      p.id,
      p.parent_id,
      c.utid,
      c.process_name,
      c.binder_reply_id,
      c.short_blocked_method,
      c.short_blocking_method,
      c.blocked_thread_name,
      c.blocking_thread_name,
      c.blocked_utid,
      c.blocking_utid,
      c.ts,
      c.dur,
      c.depth + 4 AS depth
    FROM contention p, graph AS c
    WHERE p.id = c.parent_id
  )
  SELECT
  id,
  parent_id,
  utid,
  process_name,
  binder_reply_id,
  short_blocked_method,
  short_blocking_method,
  blocked_thread_name,
  blocking_thread_name,
  blocked_utid,
  blocking_utid,
  ts,
  dur,
  depth FROM graph;

CREATE PERFETTO TABLE internal_binder_stack
AS
SELECT
  utid, ts, dur, 0 AS depth, 'client_process: ' || client_process AS name, binder_reply_id AS id
FROM internal_contention_in_binder_partition
UNION ALL
SELECT utid, ts, dur, 1 AS depth, 'client_thread: ' || client_thread AS name, binder_reply_id AS id
FROM internal_contention_in_binder_partition
UNION ALL
SELECT
  utid, ts, dur, 2 AS depth, 'server_process: ' || server_process AS name, binder_reply_id AS id
FROM internal_contention_in_binder_partition
UNION ALL
SELECT
  utid,
  ts,
  dur,
  3 AS depth,
  'interface: ' || STR_SPLIT(aidl_name, '::', IIF(aidl_name GLOB 'AIDL*', 2, 1)) AS name,
  binder_reply_id AS id
FROM internal_contention_in_binder_partition
UNION ALL
SELECT
  utid,
  ts,
  dur,
  4 AS depth,
  'method: ' || STR_SPLIT(aidl_name, '::', IIF(aidl_name GLOB 'AIDL*', 3, 2)) AS name,
  binder_reply_id AS id
FROM internal_contention_in_binder_partition;

CREATE PERFETTO TABLE internal_contention_in_binder_stack
AS
WITH
  contention AS MATERIALIZED (
    SELECT
      c.ts,
      c.dur,
      c.depth,
      c.id,
      c.binder_reply_id,
      c.utid,
      c.short_blocked_method,
      c.short_blocking_method,
      c.blocked_thread_name,
      c.blocking_thread_name
    FROM internal_contention_in_binder_graph c
  )
SELECT
  utid,
  ts,
  dur,
  depth,
  IIF(depth = 5, 'blocked thread: ', 'blocking thread: ') || IIF(blocked_thread_name GLOB 'binder:*', 'binder', blocked_thread_name)
    AS name,
  binder_reply_id AS id
FROM contention
UNION ALL
SELECT
  utid,
  ts,
  dur,
  depth + 1,
  IIF(depth = 5, 'blocked method: ', 'blocking method: ') || short_blocked_method AS name,
  binder_reply_id AS id
FROM contention
UNION ALL
SELECT
  utid,
  ts,
  dur,
  depth + 2,
  'blocking thread: ' || IIF(blocking_thread_name GLOB 'binder:*', 'binder', blocking_thread_name)
    AS name,
  binder_reply_id AS id
FROM contention
UNION ALL
SELECT
  utid,
  ts,
  dur,
  depth + 3,
  'blocking method: ' || short_blocking_method AS name,
  binder_reply_id AS id
FROM contention;

CREATE PERFETTO TABLE internal_contention_in_binder_stack_merged
AS
SELECT * FROM internal_binder_stack
UNION ALL
SELECT * FROM internal_contention_in_binder_stack ORDER BY depth;

CREATE PERFETTO FUNCTION contention_in_binder_stack(utid INT, ts LONG, dur LONG)
RETURNS TABLE(utid INT, id INT, ts LONG, dur LONG, name STRING, depth INT)
AS
WITH
  stack_start AS (
    SELECT
      utid,
      id,
      MAX(ts, $ts) AS ts,
      MIN(ts + dur, $ts + $dur) AS end_ts,
      name,
      depth
    FROM internal_contention_in_binder_stack_merged
    WHERE utid = $utid AND ((ts BETWEEN $ts AND $ts + $dur) OR ($ts BETWEEN ts AND ts + dur))
  )
SELECT
  utid,
  id,
  ts,
  end_ts - ts AS dur,
  name,
  depth
FROM stack_start;

CREATE PERFETTO FUNCTION contention_in_binder_graph(graph_title STRING, utid INT, ts LONG, dur LONG)
RETURNS TABLE(pprof BYTES)
AS
WITH
  stack_adj AS MATERIALIZED(
    SELECT
      utid,
      id,
      ts,
      dur - IFNULL(LEAD(dur) OVER (PARTITION BY utid, ts ORDER BY depth), 0) AS dur,
      name,
      depth
    FROM contention_in_binder_stack($utid, $ts, $dur)
  ),
  parent AS (
    SELECT
      cr.utid,
      cr.id,
      cr.ts,
      cr.dur,
      cr.name,
      cr.depth,
      CAT_STACKS($graph_title, cr.name) AS stack
    FROM stack_adj cr
    WHERE depth = 0
    UNION ALL
    SELECT
      child.utid,
      child.id,
      child.ts,
      child.dur,
      child.name,
      child.depth,
      CAT_STACKS(stack, child.name) AS stack
    FROM stack_adj child
    JOIN parent
      ON
        parent.utid = child.utid
        AND parent.ts = child.ts
        AND child.depth = parent.depth + 1
  )
SELECT EXPERIMENTAL_PROFILE(stack, 'duration', 'ns', dur) AS pprof FROM parent;

CREATE PERFETTO VIEW internal_contention_graph
AS
WITH
  contention AS MATERIALIZED (
    SELECT id, parent_id, ts, dur, blocked_utid AS utid FROM internal_contention_node
  ),
  graph AS (
    SELECT
      utid,
      id,
      parent_id,
      ts,
      dur,
      2 AS depth
    FROM contention
    WHERE id IS NOT NULL
    UNION ALL
    SELECT
      c.utid,
      p.id,
      p.parent_id,
      c.ts,
      c.dur,
      c.depth + 4 AS depth
    FROM contention p, graph AS c
    WHERE p.id = c.parent_id
  )
SELECT utid, id, parent_id, ts, dur, depth FROM graph;

CREATE PERFETTO VIEW internal_contention_partition
AS
SELECT utid, ts, dur FROM internal_contention_graph GROUP BY utid, ts;

CREATE PERFETTO TABLE internal_contention_stack
AS
WITH
  contention AS MATERIALIZED (
    SELECT
      c.ts,
      c.dur,
      c.depth,
      c.id,
      c.utid,
      a.short_blocked_method,
      a.short_blocking_method,
      a.blocked_thread_name,
      a.blocking_thread_name
    FROM internal_contention_graph c
    JOIN internal_contention_node a
      ON c.id = a.id
  )
SELECT utid, ts, dur, 0 AS depth, 'process: ' || process.name AS name, -1 AS id
FROM internal_contention_partition
JOIN thread
  USING (utid)
JOIN process
  USING (upid)
UNION ALL
SELECT utid, ts, dur, 1 AS depth, 'thread: ' || thread.name AS name, -1 AS id
FROM internal_contention_partition
JOIN thread
  USING (utid)
UNION ALL
SELECT
  utid,
  ts,
  dur,
  depth,
  IIF(depth = 2, 'blocked thread: ', 'blocking thread: ') || IIF(blocked_thread_name GLOB 'binder:*', 'binder', blocked_thread_name)
    AS name,
  id
FROM contention
UNION ALL
SELECT utid, ts, dur, depth + 1, IIF(depth = 2, 'blocked method: ', 'blocking method: ') || short_blocked_method AS name, id
FROM contention
UNION ALL
SELECT
  utid,
  ts,
  dur,
  depth + 2,
  'blocking thread: ' || IIF(blocking_thread_name GLOB 'binder:*', 'binder', blocking_thread_name)
    AS name,
  id
FROM contention
UNION ALL
SELECT utid, ts, dur, depth + 3, 'blocking method: ' || short_blocking_method AS name, id
FROM contention;

CREATE PERFETTO FUNCTION contention_stack(utid INT, ts LONG, dur LONG)
RETURNS TABLE(utid INT, id INT, ts LONG, dur LONG, name STRING, depth INT)
AS
WITH
  stack_start AS (
    SELECT
      utid,
      id,
      MAX(ts, $ts) AS ts,
      MIN(ts + dur, $ts + $dur) AS end_ts,
      name,
      depth
    FROM internal_contention_stack
    WHERE utid = $utid AND ((ts BETWEEN $ts AND $ts + $dur) OR ($ts BETWEEN ts AND ts + dur))
  )
SELECT
  utid,
  id,
  ts,
  end_ts - ts AS dur,
  name,
  depth
FROM stack_start
ORDER BY depth;

CREATE PERFETTO FUNCTION contention_graph(graph_title STRING, utid INT, ts LONG, dur LONG)
RETURNS TABLE(pprof BYTES)
AS
WITH
  stack_adj AS MATERIALIZED(
    SELECT
      utid,
      id,
      ts,
      dur - IFNULL(LEAD(dur) OVER (PARTITION BY utid, ts ORDER BY depth), 0) AS dur,
      name,
      depth
    FROM contention_stack($utid, $ts, $dur)
  ),
  parent AS (
    SELECT
      cr.utid,
      cr.id,
      cr.ts,
      cr.dur,
      cr.name,
      cr.depth,
      CAT_STACKS($graph_title, cr.name) AS stack
    FROM stack_adj cr
    WHERE depth = 0
    UNION ALL
    SELECT
      child.utid,
      child.id,
      child.ts,
      child.dur,
      child.name,
      child.depth,
      CAT_STACKS(stack, child.name) AS stack
    FROM stack_adj child
    JOIN parent
      ON
        parent.utid = child.utid
        AND parent.ts = child.ts
        AND child.depth = parent.depth + 1
  )
SELECT EXPERIMENTAL_PROFILE(stack, 'duration', 'ns', dur) AS pprof FROM parent;

CREATE PERFETTO TABLE internal_binder_and_contention_stack_merged
AS
SELECT * FROM internal_contention_in_binder_stack_merged
UNION ALL
SELECT * FROM internal_contention_stack;

CREATE PERFETTO TABLE internal_thread_sched
AS
SELECT utid, MIN(ts) AS start_ts, MAX(ts + dur) AS end_ts
FROM thread_state
WHERE dur > 0
GROUP BY utid;

CREATE VIEW nobinder
AS
WITH
  start AS (
    SELECT utid, ts, 'start' AS type FROM internal_binder_and_contention_stack_merged WHERE dur > 0 GROUP BY utid, ts
    UNION ALL
    SELECT utid, ts + dur AS ts, 'end' AS type FROM internal_binder_and_contention_stack_merged WHERE dur > 0 GROUP BY utid, ts
  ),
    END AS (
      SELECT
        utid,
        ts,
        COUNT(ts) AS count,
        IFNULL(LEAD(ts) OVER (PARTITION BY utid ORDER BY ts), internal_thread_sched.end_ts) AS end_ts,
        type
      FROM start
      JOIN internal_thread_sched
        USING (utid)
      GROUP BY ts
    ),
  nobinders AS MATERIALIZED(
    SELECT utid, ts, end_ts - ts AS dur, 0 AS depth FROM END WHERE type = 'end' AND count = 1
    UNION ALL
    SELECT utid, internal_thread_sched.start_ts AS ts, MIN(ts) - internal_thread_sched.start_ts AS dur, 0 AS depth
    FROM internal_contention_in_binder_partition
    JOIN internal_thread_sched
      USING (utid)
    GROUP BY utid
    HAVING MIN(ts) != internal_thread_sched.start_ts
  )
SELECT utid, ts, dur, depth, thread.name, -1 AS id FROM nobinders JOIN thread USING (utid)
UNION ALL
SELECT utid, ts, dur, depth, process.name, -1 AS id
FROM nobinders
JOIN thread
  USING (utid)
JOIN process
  USING (upid);

CREATE PERFETTO FUNCTION binder_and_contention_stack(utid INT, ts LONG, dur LONG)
RETURNS TABLE(utid INT, id INT, ts LONG, dur LONG, name STRING, depth INT)
AS
WITH
  stack_start AS (
    SELECT
      utid,
      id,
      MAX(ts, $ts) AS ts,
      MIN(ts + dur, $ts + $dur) AS end_ts,
      name,
      depth
    FROM internal_binder_and_contention_stack_merged
    WHERE utid = $utid AND ((ts BETWEEN $ts AND $ts + $dur) OR ($ts BETWEEN ts AND ts + dur))
  )
SELECT
  utid,
  id,
  ts,
  end_ts - ts AS dur,
  name,
  depth
FROM stack_start
ORDER BY depth;

CREATE PERFETTO FUNCTION binder_and_contention_graph(graph_title STRING, utid INT, ts LONG, dur LONG)
RETURNS TABLE(pprof BYTES)
AS
WITH
  stack_adj AS MATERIALIZED(
    SELECT
      utid,
      id,
      ts,
      dur - IFNULL(LEAD(dur) OVER (PARTITION BY utid, ts ORDER BY depth), 0) AS dur,
      name,
      depth
    FROM binder_and_contention_stack($utid, $ts, $dur)
  ),
  parent AS (
    SELECT
      cr.utid,
      cr.id,
      cr.ts,
      cr.dur,
      cr.name,
      cr.depth,
      CAT_STACKS($graph_title, cr.name) AS stack
    FROM stack_adj cr
    WHERE depth = 0
    UNION ALL
    SELECT
      child.utid,
      child.id,
      child.ts,
      child.dur,
      child.name,
      child.depth,
      CAT_STACKS(stack, child.name) AS stack
    FROM stack_adj child
    JOIN parent
      ON
        parent.utid = child.utid
        AND parent.ts = child.ts
        AND child.depth = parent.depth + 1
  )
SELECT EXPERIMENTAL_PROFILE(stack, 'duration', 'ns', dur) AS pprof FROM parent;
