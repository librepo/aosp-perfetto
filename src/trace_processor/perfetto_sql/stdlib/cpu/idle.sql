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

INCLUDE PERFETTO MODULE counters.intervals;

-- Gets all the cpu idle slices and info for determining deep idle time offset.
CREATE PERFETTO TABLE cpu_idle_slices(
  -- Unique identifier of the counter from which the frequency is derived.
  id INT,
  -- Joinable with counter_track.id.
  track_id INT,
  -- Starting timestamp of the slice.
  ts LONG,
  -- Duration of the slice.
  dur INT,
  -- Idle state of the CPU in the slice immediately preceding this slice,
  idle_prev INT,
  -- Idle state of the CPU that corresponds to this slice.
  idle INT,
  -- CPU that corresponds to this slice.
  cpu INT
)
AS
SELECT
  count_w_dur.id,
  count_w_dur.track_id,
  count_w_dur.ts,
  count_w_dur.dur,
  lag(
    cast_int!(IIF(count_w_dur.value = 4294967295, -1, count_w_dur.value))
  ) OVER (
    PARTITION BY count_w_dur.track_id ORDER BY count_w_dur.ts
  ) AS idle_prev,
  cast_int!(IIF(count_w_dur.value = 4294967295, -1, count_w_dur.value)) AS idle,
  track.cpu
FROM
counter_leading_intervals!((
  SELECT counter.*
  FROM counter
  JOIN cpu_counter_track track
  ON track.id = counter.track_id and track.name = 'cpuidle'
)) count_w_dur
JOIN cpu_counter_track track
ON track_id = track.id;

