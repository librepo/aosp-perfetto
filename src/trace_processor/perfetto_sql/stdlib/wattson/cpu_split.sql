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
INCLUDE PERFETTO MODULE time.conversion;
INCLUDE PERFETTO MODULE wattson.arm_dsu;
INCLUDE PERFETTO MODULE wattson.cpu_freq_idle;
INCLUDE PERFETTO MODULE wattson.curves.utils;
INCLUDE PERFETTO MODULE wattson.device_infos;

CREATE PERFETTO TABLE _stats_cpu0123 AS
SELECT
  ii.ts,
  ii.dur,
  cpu0_curve, freq_0, idle_0,
  cpu1_curve, freq_1, idle_1,
  cpu2_curve, freq_2, idle_2,
  cpu3_curve, freq_3, idle_3
FROM _interval_intersect!(
  (_stats_cpu0, _stats_cpu1, _stats_cpu2, _stats_cpu3), ()
) as ii
JOIN _stats_cpu0 ON _stats_cpu0.id = id_0
JOIN _stats_cpu1 ON _stats_cpu1.id = id_1
JOIN _stats_cpu2 ON _stats_cpu2.id = id_2
JOIN _stats_cpu3 ON _stats_cpu3.id = id_3;

CREATE PERFETTO TABLE _stats_cpu4567 AS
SELECT
  ii.ts,
  ii.dur,
  cpu4_curve, freq_4, idle_4, policy_4,
  cpu5_curve, freq_5, idle_5, policy_5,
  cpu6_curve, freq_6, idle_6, policy_6,
  cpu7_curve, freq_7, idle_7, policy_7
FROM _interval_intersect!(
  (_stats_cpu4, _stats_cpu5, _stats_cpu6, _stats_cpu7), ()
) as ii
JOIN _stats_cpu4 ON _stats_cpu4.id = id_0
JOIN _stats_cpu5 ON _stats_cpu5.id = id_1
JOIN _stats_cpu6 ON _stats_cpu6.id = id_2
JOIN _stats_cpu7 ON _stats_cpu7.id = id_3;

-- Doing interval_intersect here is slower
-- SPAN OUTER JOIN because sometimes CPU4/5/6/7 are empty tables
DROP TABLE IF EXISTS _stats_cpu01234567;
CREATE VIRTUAL TABLE _stats_cpu01234567
USING
  SPAN_OUTER_JOIN(_stats_cpu0123, _stats_cpu4567);

-- get suspend resume state as logged by ftrace.
CREATE PERFETTO TABLE _suspend_slice AS
WITH _nominal_table AS (
  SELECT
    ROW_NUMBER() OVER () as id, ts, dur, TRUE AS suspended
  FROM slice
  WHERE name GLOB "timekeeping_freeze(0)"
),
WITH _first_suspend_ts AS (
  SELECT MIN(ts) as ts
  FROM _nominal_table
),
WITH _last_suspend_slice AS (
  SELECT MAX(ts) as ts, dur
  FROM _nominal_table
),
WITH _last_trace_ts AS (
  SELECT int_value as ts
  FROM metadata
  WHERE name = 'tracing_disabled_ns'
),
SELECT
  -1 as id,
  min_ts as ts,
  ft.ts - min_ts as dur,
  FALSE as suspended
FROM _first_suspend_ts as ft, _first_cpu_timestamp
UNION ALL
SELECT
  id, ts, dur, suspended
FROM _nominal_table
UNION ALL
SELECT
  (SELECT COUNT(*) FROM _nominal_table) + 1 as id,
  lss.ts + lss.dur as ts
  lt.ts - lss.ts - lss.dur as dur,
  FALSE as suspended
FROM _last_suspend_slice as lss, last_trace_ts as lt;


CREATE PERFETTO TABLE _idle_freq_l3_hit_l3_miss_slice AS
SELECT
  ii.ts,
  ii.dur,
  l3_hit_rate,
  l3_miss_rate
FROM _interval_intersect!(
  (_arm_l3_hit_rate, _arm_l3_miss_rate, _suspend_slice), ()
) as ii
JOIN _arm_l3_hit_rate ON _arm_l3_hit_rate.id = id_0
JOIN _arm_l3_miss_rate ON _arm_l3_miss_rate.id = id_1
JOIN _suspend_slice ON _suspend_slice.id = id_2;
