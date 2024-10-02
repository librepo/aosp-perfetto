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

-- Gets devfreq frequency slices based on device queried
CREATE PERFETTO FUNCTION _get_devfreq_counters(device STRING)
RETURNS TABLE(ts LONG, dur INT, freq INT) AS
SELECT
  ts,
  LEAD(ts, 1, trace_end()) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  cast_int!(value) AS freq
FROM counter AS c
JOIN devfreq_counter_track AS t ON c.track_id = t.id
WHERE t.name = $device;

-- ARM DSU device frequency counters
CREATE PERFETTO TABLE _devfreq_dsu_counter AS
SELECT
  ts, dur, freq as dsu_freq
FROM _get_devfreq_counters("dsu");

