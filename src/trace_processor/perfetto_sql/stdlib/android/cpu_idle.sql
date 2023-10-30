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

-- CPU frequency counter per core.
CREATE VIEW internal_cpu_freq_counter
AS
SELECT
  ts,
  dur,
  value AS freq_value,
  cct.cpu
FROM experimental_counter_dur ecd
LEFT JOIN cpu_counter_track cct
  ON ecd.track_id = cct.id
WHERE cct.name = 'cpufreq';

-- CPU idle counter per core.
CREATE VIEW internal_cpu_idle_counter
AS
SELECT
  ts,
  dur,
  iif(value = 4294967295, -1, CAST(value AS int)) AS idle_value,
  cct.cpu
FROM experimental_counter_dur ecd
LEFT JOIN cpu_counter_track cct
  ON ecd.track_id = cct.id
WHERE cct.name = 'cpuidle';

-- Combined cpu freq & idle counter
CREATE VIRTUAL TABLE internal_freq_idle_counter
USING
  span_join(internal_cpu_freq_counter PARTITIONED cpu, internal_cpu_idle_counter PARTITIONED cpu);

-- Aggregates cpu idle statistics per core.
--
-- @column cpu           CPU core number.
-- @column idle_state    CPU idle state.
-- @column idle_count    Count to enter idle state.
-- @column idle_dur      Duration of idle state in nanoseconds.
-- @column idle_pct      Percentage of the core in idle state.
-- @column idle_avg_dur  Average CPU idle state entry and exit duration in nanoseconds. 
CREATE VIEW android_cpu_idle_stats
AS
WITH
total AS (
  SELECT
    cpu,
    sum(dur) AS dur
  FROM internal_freq_idle_counter
  GROUP BY cpu
)
SELECT
  cpu,
  (idle_value + 1) AS idle_state,
  COUNT(idle_value) AS idle_count,
  SUM(dur) AS idle_dur_ms,
  SUM(dur) * 100.0 / (SELECT dur FROM total t WHERE t.cpu = ific.cpu) AS idle_pct,
  SUM(dur) / COUNT(idle_value) AS idle_avg_dur
FROM internal_freq_idle_counter ific
WHERE idle_value >=0
GROUP BY cpu, idle_value;

