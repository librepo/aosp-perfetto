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

-- This module contains helpers for computing the thread-level parallelism counters,
-- including how many threads were runnable at a given time and how many threads
-- where running at a given point in time.

INCLUDE PERFETTO MODULE common.cpus;
INCLUDE PERFETTO MODULE common.segment_operations;

-- Number of threads which where runnable (but not running) in the given time interval.
-- @column ts  Timestamp when the runnable thread count changed to the current value.
-- @column runnable_thread_count  Number of runnable threads, covering the range from this
-- timestamp to the next row's timestamp.
CREATE PERFETTO TABLE sched_runnable_thread_count AS
WITH
runnable AS (
  SELECT ts, dur FROM thread_state
  where state = 'R'
)
SELECT
  ts, value as runnable_thread_count
FROM segment_overlap_count!(runnable, ts, dur);

-- Number of CPUs which where active (running tasks) in the given time interval.
-- @column ts  Timestamp when the number of active CPU changed.
-- @column active_cpu_count Number of active CPUs, covering the range from this
-- timestamp to the next row's timestamp.
CREATE PERFETTO TABLE sched_active_cpu_count AS
WITH
-- Filter sched events corresponding to running tasks.
-- utid=0 is the swapper thread / idle task.
tasks AS (
  SELECT ts, dur
  FROM sched
  WHERE utid != 0
)
SELECT
  ts, value as active_cpu_count
FROM segment_overlap_count!(tasks, ts, dur);

-- Number of CPUs of the given type which where active (running tasks) in the given time interval.
-- @arg core_type  Type of the CPU core as reported by GUESS_CPU_SIZE. Usually 'big', 'mid' or 'little'.
-- @column ts  Timestamp when the number of active CPU changed.
-- @column active_cpu_count Number of active CPUs, covering the range from this
-- timestamp to the next row's timestamp.
CREATE PERFETTO FUNCTION sched_active_cpu_count_for_core_type(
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
)
SELECT
  ts, value as active_cpu_count
FROM segment_overlap_count!(tasks, ts, dur);
