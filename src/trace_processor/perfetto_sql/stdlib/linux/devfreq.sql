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

-- Gets devfreq frequency counter based on device queried
CREATE PERFETTO FUNCTION _get_devfreq_counters(device STRING)
RETURNS TABLE(ts LONG, dur INT, freq INT) AS
SELECT
  count_w_dur.ts,
  count_w_dur.dur,
  cast_int!(count_w_dur.value) as freq
FROM counter_leading_intervals!((
  SELECT c.*
  FROM counter c
  JOIN counter_track ct ON ct.id = c.track_id AND ct.name = $device
)) AS count_w_dur
JOIN counter_track AS ct ON track_id = ct.id;

-- ARM DSU device frequency counters
CREATE PERFETTO TABLE _devfreq_dsu_counter AS
SELECT
  ts, dur, freq as dsu_freq
FROM _get_devfreq_counters("dsufreq");

