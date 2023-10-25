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

SELECT IMPORT('experimental.flat_slices');

CREATE PERFETTO TABLE gc_flat_slice
AS
WITH
  gc_slice AS (
    SELECT
      slice_id,
      slice.ts AS slice_ts,
      IIF(slice.dur = -1, end_ts - slice.ts, slice.dur) AS slice_dur,
      slice.name AS slice_name
    FROM slice, trace_bounds
    WHERE slice.name GLOB '* concurrent copying GC'
  )
SELECT
  f.ts,
  f.dur,
  f.utid,
  f.depth,
  f.name,
  slice_name,
  slice_ts,
  slice_dur,
  gc_slice.slice_name AS cur_gc_phase,
  gc_slice.slice_id AS cur_gc_id
FROM experimental_slice_flattened f
JOIN ancestor_slice(f.slice_id) anc
JOIN gc_slice
  ON anc.id = gc_slice.slice_id
UNION ALL
SELECT
  f.ts,
  f.dur,
  f.utid,
  f.depth,
  f.name,
  slice_name,
  slice_ts,
  slice_dur,
  gc_slice.slice_name AS cur_gc_phase,
  gc_slice.slice_id AS cur_gc_id
FROM experimental_slice_flattened f
JOIN gc_slice
  USING (slice_id);

CREATE VIEW gc_thread_state
AS
SELECT thread_state.*, thread.name AS thread_name, process.name AS process_name, upid
FROM thread_state
JOIN thread
  USING (utid)
JOIN process
  USING (upid);

CREATE VIRTUAL TABLE gc_flat_thread_state_raw
USING
  SPAN_LEFT_JOIN(gc_thread_state PARTITIONED utid, gc_flat_slice PARTITIONED utid);

CREATE TABLE gc_flat_thread_state
AS
WITH
  x AS (
    SELECT
      *,
      LAG(slice_ts) OVER (PARTITION BY utid ORDER BY ts) AS prev_slice_ts,
      LAG(slice_dur) OVER (PARTITION BY utid ORDER BY ts) AS prev_slice_dur,
      LAG(cur_gc_phase) OVER (PARTITION BY utid ORDER BY ts) AS prev_gc_phase,
      LAG(cur_gc_id) OVER (PARTITION BY utid ORDER BY ts) AS prev_gc_id,
      LAG(name) OVER (PARTITION BY utid ORDER BY ts) AS prev_name,
      LEAD(name) OVER (PARTITION BY utid ORDER BY ts) AS next_name,
      LEAD(cur_gc_id) OVER (PARTITION BY utid ORDER BY ts) AS next_gc_id,
      LEAD(cur_gc_phase) OVER (PARTITION BY utid ORDER BY ts) AS next_gc_phase,
      LEAD(slice_ts) OVER (PARTITION BY utid ORDER BY ts) AS next_slice_ts,
      LEAD(slice_dur) OVER (PARTITION BY utid ORDER BY ts) AS next_slice_dur
    FROM gc_flat_thread_state_raw
  )
SELECT * FROM x WHERE name IS NOT NULL OR prev_name IS NOT NULL OR next_name IS NOT NULL;

CREATE TABLE proc_mem
AS
WITH
  x AS (
    SELECT
      c.ts,
      IFNULL(lead(c.ts) OVER (PARTITION BY track_id ORDER BY c.ts), trace_bounds.end_ts) - ts
        AS dur,
      process.upid,
      IIF(t.name = 'Heap size (KB)', 'mem.heap', t.name) AS track_name,
      CAST(c.value AS INT) AS value
    FROM counter c, trace_bounds
    JOIN process_counter_track t
      ON c.track_id = t.id
    INNER JOIN process
      USING (upid)
    WHERE
      t.name = 'mem.rss.anon'
      OR t.name = 'mem.swap'
      OR t.name = 'GPU Memory'
      OR t.name = 'mem.rss.file'
      OR t.name = 'mem.rss.shmem'
      OR t.name = 'Heap size (KB)'
      OR t.name = 'mem.unreclaimable'
      OR t.name = 'mem.rss'
  )
SELECT ts, dur, upid, track_name, value FROM x WHERE track_name = 'mem.heap';

CREATE VIRTUAL TABLE gc_sched_and_mem
USING
  SPAN_LEFT_JOIN(gc_flat_thread_state PARTITIONED upid, proc_mem PARTITIONED upid);

CREATE TABLE gc
AS
SELECT
  ts,
  dur,
  upid,
  utid,
  id AS thread_state_id,
  cpu,
  state,
  io_wait,
  blocked_function,
  waker_utid,
  irq_context,
  thread_name,
  process_name,
  COALESCE(depth, -1) AS slice_depth,
  name,
  slice_name,
  slice_ts,
  slice_dur,
  ROUND(value / 1e3, 2) AS heap_mb,
  COALESCE(cur_gc_phase, next_gc_phase, prev_gc_phase) AS gc_phase,
  COALESCE(cur_gc_id, next_gc_id, prev_gc_id) AS gc_id,
  COALESCE(slice_ts, next_slice_ts, prev_slice_ts) AS gc_ts,
  COALESCE(slice_dur, next_slice_dur, prev_slice_dur) AS gc_dur
FROM gc_sched_and_mem;

CREATE TABLE gc_agg
AS
WITH
  x AS (
    SELECT
      utid,
      upid,
      thread_name,
      process_name,
      CASE
		WHEN gc_phase GLOB '*young*' THEN 'young'
		WHEN gc_phase LIKE '*NativeAlloc*' THEN 'native_alloc'
		WHEN gc_phase LIKE '%CollectorTransition%' THEN 'collector_transition'
		WHEN gc_phase LIKE '%Explicit%' THEN 'explicit'
		ELSE 'full'
	  END AS type,
      gc_id,
      gc_ts,
      gc_dur,
      MIN(heap_mb) AS min_heap_mb,
      MAX(heap_mb) AS max_heap_mb,
      SUM(IIF(state = 'Running', dur, 0)) AS running_dur,
      SUM(IIF(state = 'R' OR state = 'R+', dur, 0)) AS runnable_dur,
      SUM(IIF(state = 'D', dur, 0)) AS unint_dur,
      SUM(IIF(state = 'S', dur, 0)) AS int_dur
    FROM gc
    GROUP BY gc_id
  )
SELECT
  type,
  utid,
  upid,
  thread_name,
  process_name,
  gc_id AS id,
  gc_ts AS ts,
  gc_dur AS dur,
  max_heap_mb,
  min_heap_mb,
  ROUND(max_heap_mb - min_heap_mb, 1) AS diff_heap_mb,
  running_dur,
  runnable_dur,
  unint_dur,
  int_dur,
  'slice' AS table_name
FROM x;

CREATE TABLE gc_processes AS
SELECT
  type,
  id,
  ts,
  dur,
  'slice' AS table_name,
  process_name,
  COUNT(*) AS count,
  SUM(diff_heap_mb) AS total_heap_mb,
  SUM(dur) AS total_dur,
  SUM(running_dur) AS total_running_dur,
  SUM(runnable_dur) AS total_runnable_dur,
  SUM(unint_dur) AS total_unint_dur,
  SUM(int_dur) AS total_int_dur,
  MAX(ts + dur) - MIN(ts) AS range_dur
FROM gc_agg
GROUP BY id;

CREATE TABLE gc_debug_track AS
SELECT id, ts, dur, type AS name, 'slice' AS table_name FROM gc_processes
UNION ALL
SELECT id, ts, dur, process_name AS name, 'slice' AS table_name FROM gc_processes
UNION ALL
SELECT id, ts, dur, total_heap_mb AS name, 'slice' AS table_name FROM gc_processes
UNION ALL
SELECT id, ts, dur, 'wall_dur_ms: ' || CAST(total_dur/1e6 AS INT) AS name, 'slice' AS table_name FROM gc_processes
UNION ALL
SELECT id, ts, dur, 'running_dur: ' || CAST(total_running_dur/1e6 AS INT) AS name, 'slice' AS table_name FROM gc_processes;
