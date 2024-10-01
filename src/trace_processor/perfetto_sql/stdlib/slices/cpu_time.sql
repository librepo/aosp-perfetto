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

INCLUDE PERFETTO MODULE intervals.intersect;
INCLUDE PERFETTO MODULE linux.cpu.utilization.slice;

-- Time each thread slice spent running on CPU.
-- Requires scheduling data to be available in the trace.
CREATE PERFETTO TABLE thread_slice_cpu_time(
    -- Slice id.
    id INT,
    -- Duration of the time the slice was running.
    cpu_time INT) AS
WITH slice_with_utid AS (
  SELECT
      slice.id,
      slice.ts,
      slice.dur,
      utid
  FROM slice
  JOIN thread_track ON slice.track_id = thread_track.id
  JOIN thread USING (utid)
  WHERE utid != 0 AND dur > 0)
SELECT id_0 AS id, SUM(dur) AS cpu_time
FROM _interval_intersect!((slice_with_utid, (SELECT * FROM sched WHERE dur > 0)), (utid)) ii
GROUP BY 1
ORDER BY 1;

-- CPU cycles per each slice.
CREATE PERFETTO VIEW thread_slice_cpu_cycles(
  -- Id of a slice. Alias of `slice.id`.
  id INT,
  -- Name of the slice.
  name STRING,
  -- Id of the thread the slice is running on. Alias of `thread.id`.
  utid INT,
  -- Name of the thread.
  thread_name STRING,
  -- Id of the process the slice is running on. Alias of `process.id`.
  upid INT,
  -- Name of the process.
  process_name STRING,
  -- Sum of CPU millicycles. Null if frequency couldn't be fetched for any
  -- period during the runtime of the slice.
  millicycles INT,
  -- Sum of CPU megacycles. Null if frequency couldn't be fetched for any
  -- period during the runtime of the slice.
  megacycles INT
) AS
SELECT
  id, 
  name,
  utid, 
  thread_name,
  upid, 
  process_name,
  millicycles, 
  megacycles
FROM cpu_cycles_per_slice;
