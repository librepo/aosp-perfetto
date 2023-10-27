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

-- Converts dvfs counter to slice.
--
-- @column counter_name     Counter name of the slice.
-- @column counter_ts       Timestamp when counter value of the slice changed.
-- @column counter_val      Counter value of the slice.
-- @column counter_dur 	    Counter duration of the slice.
CREATE VIEW android_dvfs_counter_slice AS
SELECT
  counter_track.name AS counter_name,
  counter.ts AS counter_ts,
  counter.value AS counter_val,
  LEAD(counter.ts, 1, (SELECT end_ts + 1 FROM trace_bounds))
  OVER (PARTITION BY counter_track.id ORDER BY counter.ts) - counter.ts AS counter_dur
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
ORDER BY ts;

-- Aggregates dvfs counter slice for statistic.
--
-- @column counter_name     Counter name on which all the other values are aggregated on.
-- @column counter_max      Max of all counter values for the counter name.
-- @column counter_min      Min of all counter values for the counter name.
-- @column counter_dur      Duration between the first and last counter value for the counter name.
-- @column counter_wgt_avg  Weighted avergate of all the counter values for the counter name.
CREATE VIEW android_dvfs_counter_stats AS
SELECT
  counter_name,
  MAX(counter_val) AS counter_max,
  MIN(counter_val) AS counter_min,
  (MAX(counter_ts) - MIN(counter_ts)) AS counter_dur,
  (SUM(counter_dur * counter_val) / SUM(counter_dur)) AS counter_wgt_avg
FROM android_dvfs_counter_slice
WHERE android_dvfs_counter_slice.counter_dur > 0
GROUP BY counter_name;


-- Aggregates dvfs counter slice for residency
--
-- @column counter_name     Counter name on which all the other values are aggregated on.
-- @column counter_val      Counter value of the residency.
-- @column counter_dur      Total duration of the residency.
-- @column counter_pct      Percentage of the residency.
CREATE VIEW android_dvfs_counter_residency AS
WITH
total AS (
  SELECT
    counter_name,
    SUM(counter_dur) AS dur
  FROM android_dvfs_counter_slice
  WHERE counter_dur > 0
  GROUP BY counter_name
)
SELECT
  android_dvfs_counter_slice.counter_name,
  android_dvfs_counter_slice.counter_val,
  SUM(android_dvfs_counter_slice.counter_dur) AS counter_dur,
  (SUM(android_dvfs_counter_slice.counter_dur) * 100.0 / total.dur) AS counter_pct
FROM android_dvfs_counter_slice
JOIN total
  USING (counter_name)
WHERE android_dvfs_counter_slice.counter_dur > 0
GROUP BY 1, 2;
