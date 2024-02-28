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

-- The purpose of this module is to provide high level aggregates of system utilization, akin to /proc/stat results. 

-- Returns the timestamp of the start of the bucket that contains the |ts|.
CREATE PERFETTO FUNCTION _bucket_start(ts INT, size INT) RETURNS INT AS
SELECT int!(($ts/$size)*$size);

-- Returns number of buckets from start to the end of the trace.
CREATE PERFETTO FUNCTION _bucket_count(size INT) RETURNS INT AS
SELECT
    (_bucket_start(TRACE_END(), $size) - _bucket_start(TRACE_START(), $size))/int!($size) + 1;

-- Returns a table with only |ROW_NUM()| column up to |upper_limit|.
-- NOTE: Assumes |upper_limit| is smaller than row count of raw table.
CREATE PERFETTO FUNCTION _number_generator(upper_limit INT)
RETURNS TABLE(id INT) AS
SELECT id FROM raw LIMIT $upper_limit;

-- Returns a table of buckets with first bucket being the bucket that
-- contains the TRACE_START() and last one containing TRACE_END().
CREATE PERFETTO FUNCTION _buckets(size INT)
RETURNS TABLE (ts INT, ts_end INT) AS
SELECT
    _bucket_start(TRACE_START(), $size) + (id * $size) AS ts,
    _bucket_start(TRACE_START(), $size) + ((id + 1) * $size) AS ts_end
FROM _number_generator(
   (_bucket_start(TRACE_END(), $size) - _bucket_start(TRACE_START(), $size))/int!($size) + 1);

-- Returns a table with unnormalized system utilization per period.
-- Utilization is calculated by sum of average utilization of each CPU in each
-- period, which is defined as a multiply of |period_lenght|. For this reason
-- first and last period might have lower then real utilization. 
CREATE PERFETTO FUNCTION sched_unnormalized_utilization_per_period(
  -- Length of the period on which utilization should be averaged.
  period_length INT
)
RETURNS TABLE (
  -- Start of the period.
  ts INT, 
  -- Sum of average utilization over period.
  -- Note: as the data is unnormalized, the values will be in the
  -- [0, cpu_count] range.
  utilization DOUBLE
) AS
WITH unagg AS (
SELECT
  b.ts AS bucket_start,
  IIF(s.ts_end < b.ts_end, s.ts_end, b.ts_end) - s.ts AS dur_in_bucket
FROM sched s
JOIN _buckets($period_length) b ON (s.ts >= b.ts AND s.ts < b.ts_end)
WHERE s.utid != 0)
SELECT
  bucket_start AS ts,
  SUM(dur_in_bucket)/double!($period_length) AS utilization
FROM unagg
GROUP BY 1;

-- Returns a table with system utilization per period.
-- Utilization is calculated as an average utilisation of the system in each
-- period, which is defined as a multiply of |period_lenght|. For this reason
-- first and last period might have lower then real utilization.
CREATE PERFETTO FUNCTION sched_utilization_per_period(
  -- Length of the period on which utilization should be averaged.
  period_length INT
)
RETURNS TABLE (
  -- Start of the period.
  ts INT,
  -- Average utilization over period.
  -- Note: as the data is normalized, the values will be in the [0, 1] range.
  utilization DOUBLE
) AS
SELECT
    ts,
    utilization/(SELECT MAX(cpu) FROM sched) AS utilization
FROM sched_unnormalized_utilization_per_period($period_length);

-- Table with unnormalized system utilization per second.
-- Utilization is calculated by sum of average utilization of each CPU every
-- second. For this reason first and last second might have lower then real
-- utilization.
CREATE PERFETTO TABLE sched_unnormalized_utilization_per_second(
  -- Timestamp.
  ts INT,
  -- Sum of average utilization over second.
  -- Note: as the data is unnormalized, the values will be in the
  -- [0, cpu_count] range.
  utilization DOUBLE
) AS
SELECT ts, utilization FROM sched_unnormalized_utilization_per_period(time_from_s(1));

-- Table with system utilization per second.
-- Utilization is calculated by sum of average utilization of the system every
-- second. For this reason first and last second might have lower then real
-- utilization.
CREATE PERFETTO TABLE sched_utilization_per_second(
  -- Start of the period.
  ts INT,
  -- Average utilization over second.
  -- Note: as the data is normalized, the values will be in the [0, 1] range.
  utilization DOUBLE
) AS
SELECT ts, utilization FROM sched_utilization_per_period(time_from_s(1));