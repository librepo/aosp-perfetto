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

-- Number of threads which where runnable (but not running) in the given time interval.
-- @column ts  Timestamp when the runnable thread count changed to the current value.
-- @column runnable_thread_count  Number of runnable threads, covering the range from this 
-- timestamp to the next row's timestamp.

INCLUDE PERFETTO MODULE common.cpus;

CREATE PERFETTO TABLE runnable_thread_count AS
WITH
runnable AS (
  SELECT ts, dur FROM thread_state
  where state = 'R'
),
-- TODO(altimin): replace this with a macro call computing intervals join when perfetto starts supporting macros.
starts AS (
  SELECT
    1 AS delta,
    ts
  FROM runnable),
ends AS (
  SELECT
    -1 AS delta,
    ts + dur AS ts
  FROM runnable
  WHERE dur >= 0
),
events AS (
  SELECT * FROM starts
  UNION ALL
  SELECT * FROM ends
),
-- Merge events with the same timestamp to avoid artifacts in the data.
merged_events AS (
  SELECT
    ts,
    sum(delta) AS delta
  FROM events
  GROUP BY ts
)
SELECT
  ts,
  sum(delta) over (
    ORDER BY ts, delta
    ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW
  ) AS runnable_thread_count
FROM merged_events
ORDER BY ts;

-- Number of CPUs which where active (running tasks) in the given time interval.
-- @column ts  Timestamp when the number of active CPU changed.
-- @column active_cpu_count Number of active CPUs, covering the range from this
-- timestamp to the next row's timestamp.
CREATE PERFETTO TABLE active_cpu_count AS
WITH
-- Filter sched events corresponding to running tasks.
-- utid=0 is the swapper thread / idle task.
tasks AS (
  SELECT ts, dur
  FROM sched
  WHERE utid != 0
),
-- TODO(altimin): replace this with a macro call computing intervals join when perfetto starts supporting macros.
starts AS (
  SELECT
    1 AS delta,
    ts
  FROM tasks),
ends AS (
  SELECT
    -1 AS delta,
    ts + dur AS ts
  FROM tasks
  WHERE dur >= 0
),
events AS (
  SELECT * FROM starts
  UNION ALL
  SELECT * FROM ends
),
-- Merge events with the same timestamp to avoid artifacts in the data.
merged_events AS (
  SELECT
    ts,
    sum(delta) AS delta
  FROM events
  GROUP BY ts
)
SELECT
  ts,
  sum(delta) over (
    ORDER BY ts, delta
    ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW
  ) AS active_cpu_count
FROM merged_events
ORDER BY ts;

-- Number of CPUs of the given type which where active (running tasks) in the given time interval.
-- @arg core_type  Type of the CPU core as reported by GUESS_CPU_SIZE. Usually 'big', 'mid' or 'little'.
-- @column ts  Timestamp when the number of active CPU changed.
-- @column active_cpu_count Number of active CPUs, covering the range from this
-- timestamp to the next row's timestamp.
CREATE PERFETTO FUNCTION active_cpu_count_for_core_type(
  core_type STRING
) RETURNS TABLE(
  ts LONG,
  active_cpu_count LONG
) AS
WITH
-- Materialise the relevant cores to avoid calling a function for each row of the sched table.
cores AS MATERIALIZED (
  SELECT cpu_index
  FROM cpus
  WHERE size = $core_type
),
-- Filter sched events corresponding to running tasks.
-- utid=0 is the swapper thread / idle task.
tasks AS (
  SELECT ts, dur
  FROM sched
  WHERE
    cpu IN (SELECT cpu_index FROM cores)
    AND utid != 0
),
-- TODO(altimin): replace this with a macro call computing intervals join when perfetto starts supporting macros.
starts AS (
  SELECT
    1 AS delta,
    ts
  FROM tasks),
ends AS (
  SELECT
    -1 AS delta,
    ts + dur AS ts
  FROM tasks
  WHERE dur >= 0
),
events AS (
  SELECT * FROM starts
  UNION ALL
  SELECT * FROM ends
),
-- Merge events with the same timestamp to avoid artifacts in the data.
merged_events AS (
  SELECT
    ts,
    sum(delta) AS delta
  FROM events
  GROUP BY ts
)
SELECT
  ts,
  sum(delta) over (
    ORDER BY ts, delta
    ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW
  ) as active_cpu_count
FROM merged_events
ORDER BY ts;


