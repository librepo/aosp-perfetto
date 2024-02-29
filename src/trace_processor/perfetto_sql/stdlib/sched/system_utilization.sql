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

INCLUDE PERFETTO MODULE time.conversion;

-- The purpose of this module is to provide high level aggregates of system
-- utilization, akin to /proc/stat results.

-- Returns the timestamp of the start of the bucket that contains the |ts|.
CREATE PERFETTO FUNCTION _bucket_start(ts INT, size INT) RETURNS INT AS
SELECT cast_int!(($ts/$size)*$size);

-- Returns a table of buckets with first bucket being the bucket that
-- contains the TRACE_START() and last one containing TRACE_END().
CREATE PERFETTO FUNCTION _buckets(size INT)
RETURNS TABLE (ts INT) AS
SELECT
    _bucket_start(TRACE_START(), $size) + (id * $size) AS ts
-- We are using the biggest available table for source of ids. If the table is
-- too small for specified size, the results would be invalid.
FROM raw 
-- Calculate the number of buckets required to cover the trace.
LIMIT (
  _bucket_start(TRACE_END(), $size) - 
  _bucket_start(TRACE_START(), $size)
  )/cast_int!($size) + 1;

-- Returns a table of utilization per given period.
-- Utilization is calculated as sum of average utilization of each CPU in each
-- period, which is defined as a multiply of |interval|. For this reason
-- first and last period might have lower then real utilization.
CREATE PERFETTO MACRO sched_avg_utilization_per_period(
  -- Length of the period on which utilization should be averaged.
  interval Expr,
  -- Either sched table or its filtered down version.
  sched_table TableOrSubquery
)
-- The returned table has the schema (ts UINT32, utilization DOUBLE,
--  unnormalized_utilization DOUBLE).
RETURNS TableOrSubquery AS (
WITH unagg AS (
SELECT
  b.ts AS ts,
  IIF(s.ts_end < b.ts + $interval, s.ts_end, b.ts + $interval) -
  IIF(s.ts < b.ts, b.ts, s.ts) AS dur
FROM $sched_table s
JOIN _buckets($interval) b ON (
  s.utid != 0 
  AND b.ts <= s.ts 
  AND s.ts < b.ts + $interval)
)
SELECT
  ts,
  SUM(dur)/(cast_double!($interval) * (SELECT MAX(cpu) + 1 FROM sched)) AS utilization,
  SUM(dur)/cast_double!($interval) AS unnormalized_utilization
FROM unagg
GROUP BY 1);

-- Returns a table of system utilization per given period.
-- Utilization is calculated as sum of average utilization of each CPU in each
-- period, which is defined as a multiply of |interval|. For this reason
-- first and last period might have lower then real utilization.
CREATE PERFETTO FUNCTION sched_utilization_per_period(
  -- Length of the period on which utilization should be averaged.
  interval INT)
RETURNS TABLE (ts INT, utilization DOUBLE, unnormalized_utilization DOUBLE) AS
SELECT * FROM sched_avg_utilization_per_period!($interval, sched);

-- Returns a table of process utilization per given period.
-- Utilization is calculated as sum of average utilization of each CPU in each
-- period, which is defined as a multiply of |interval|. For this reason
-- first and last period might have lower then real utilization.
CREATE PERFETTO FUNCTION sched_process_utilization_per_period(
    interval INT,
    upid INT
) RETURNS TABLE (ts INT, utilization DOUBLE, unnormalized_utilization DOUBLE) AS
WITH sched_for_upid AS (
  SELECT 
    ts,
    ts_end,
    utid
  FROM sched
  JOIN thread USING (utid)
  JOIN process USING (upid)
  WHERE upid = $upid
) SELECT * FROM sched_avg_utilization_per_period!($interval, sched_for_upid);

-- Returns a table of thread utilization per given period.
-- Utilization is calculated as sum of average utilization of each CPU in each
-- period, which is defined as a multiply of |interval|. For this reason
-- first and last period might have lower then real utilization.
CREATE PERFETTO FUNCTION sched_thread_utilization_per_period(
    interval INT,
    utid INT
) RETURNS TABLE (ts INT, utilization DOUBLE, unnormalized_utilization DOUBLE) AS
WITH sched_for_utid AS (
  SELECT 
    ts,
    ts_end,
    utid
  FROM sched
  WHERE utid = $utid
) SELECT * FROM sched_avg_utilization_per_period!($interval, sched_for_utid);

-- Returns a table of process utilization per second.
-- Utilization is calculated as sum of average utilization of each CPU in each
-- period, which is defined as a multiply of |interval|. For this reason
-- first and last period might have lower then real utilization.
CREATE PERFETTO FUNCTION sched_process_utilization_per_second(
  upid INT
) RETURNS TABLE (ts INT, utilization DOUBLE, unnormalized_utilization DOUBLE) AS
SELECT * FROM sched_process_utilization_per_period(time_from_s(1), $upid);

-- Returns a table of thread utilization per second.
-- Utilization is calculated as sum of average utilization of each CPU in each
-- period, which is defined as a multiply of |interval|. For this reason
-- first and last period might have lower then real utilization.
CREATE PERFETTO FUNCTION sched_thread_utilization_per_second(
  utid INT
) RETURNS TABLE (ts INT, utilization DOUBLE, unnormalized_utilization DOUBLE) AS
SELECT * FROM sched_thread_utilization_per_period(time_from_s(1), $utid);


--
-- Tables
--

-- Table with system utilization per second.
-- Utilization is calculated by sum of average utilization of each CPU every
-- second. For this reason first and last second might have lower then real
-- utilization.
CREATE PERFETTO TABLE sched_utilization_per_second(
  -- Timestamp of start of a second.
  ts INT,
  -- Sum of average utilization over period.
  -- Note: as the data is normalized, the values will be in the
  -- [0, 1] range.
  utilization DOUBLE,
  -- Sum of average utilization over all CPUs over period.
  -- Note: as the data is unnormalized, the values will be in the
  -- [0, cpu_count] range.
  unnormalized_utilization DOUBLE
) AS
SELECT
  ts,
  utilization,
  unnormalized_utilization
FROM sched_utilization_per_period(time_from_s(1));

