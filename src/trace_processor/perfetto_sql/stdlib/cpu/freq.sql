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

-- Slice information for each frequency change for each CPU.
CREATE PERFETTO TABLE cpu_freq_slices(
  -- Unique identifier of the counter from which the frequency is derived.
  id INT,
  -- Joinable with counter_track.id.
  track_id INT,
  -- Starting timestamp of the slice.
  ts LONG,
  -- Duration of the slice.
  dur INT,
  -- Frequency of the CPU that corresponds to this slice.
  freq INT,
  -- CPU that corresponds to this slice.
  cpu INT
) AS
SELECT
  counter_with_dur.id,
  counter_with_dur.track_id,
  counter_with_dur.ts,
  counter_with_dur.dur,
  cast_int!(counter_with_dur.value) as freq,
  track.cpu
FROM
counter_leading_intervals!((
  SELECT counter.*
  FROM counter
  JOIN cpu_counter_track track
  ON track.id = counter.track_id AND track.name = 'cpufreq'
)) counter_with_dur
JOIN cpu_counter_track track
ON track_id = track.id;

