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

-- Aggregates dvfs counter state.
--
-- @column counter_name	counter name on which all the other values are aggregated on.
-- @column counter_max    Max of all counter values for the counter name.
-- @column counter_min    Min of all counter values for the counter name.
-- @column counter_dur    Duration between the first and last counter value for the counter name.
-- @column counter_count  Count of all the counter values for the counter name.
-- @column counter_wgt_avg    Weighted avergate of all the counter values for the counter name.
CREATE VIEW dvfs_counter_stats AS
WITH
  counter_slice AS (
    SELECT
      counter.track_id AS track_id,
      counter_track.name AS counter_name,
      counter.ts,
      counter.value,
      LEAD(counter.ts, 1, (SELECT end_ts + 1 FROM trace_bounds))
        OVER (PARTITION BY counter_track.id ORDER BY counter.ts) - counter.ts AS duration
    FROM counter
    JOIN counter_track
      ON counter.track_id = counter_track.id
    WHERE
      counter_track.name IN (
        'domain@0 Frequency',
        'domain@1 Frequency',
        'domain@2 Frequency',
        '17000010.devfreq_mif Frequency',
        '17000020.devfreq_int Frequency',
        '17000090.devfreq_dsu Frequency',
        '170000a0.devfreq_bci Frequency',
        'dsu_throughput Frequency',
        'bus_throughput Frequency',
        'cpu0dsu Frequency',
        'cpu1dsu Frequency',
        'cpu2dsu Frequency',
        'cpu3dsu Frequency',
        'cpu4dsu Frequency',
        'cpu5dsu Frequency',
        'cpu6dsu Frequency',
        'cpu7dsu Frequency',
        'cpu8dsu Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu0_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu1_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu2_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu3_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu4_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu5_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu6_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu7_memlat@17000010 Frequency',
        'gs_memlat_devfreq:devfreq_mif_cpu8_memlat@17000010 Frequency')
    ORDER BY ts
  )
SELECT
  counter_name,
  MAX(value) AS counter_max,
  MIN(value) AS counter_min,
  MAX(ts) - MIN(ts) AS counter_dur,
  SUM(duration * value) / SUM(duration) AS counter_weighted_avg
FROM counter_slice
WHERE duration > 0
GROUP BY counter_name;
