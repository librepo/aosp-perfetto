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

CREATE PERFETTO MACRO _stats_ii_subquery(tab TableOrSubquery)
RETURNS TableOrSubquery AS (SELECT _auto_id AS id, * FROM $tab);

CREATE PERFETTO TABLE _stats_cpu0123 AS
SELECT
  ii.ts,
  ii.dur,
  cpu0_curve, freq_0, idle_0,
  cpu1_curve, freq_1, idle_1,
  cpu2_curve, freq_2, idle_2,
  cpu3_curve, freq_3, idle_3
FROM _interval_intersect!(
  (
    _stats_ii_subquery!(_stats_cpu0),
    _stats_ii_subquery!(_stats_cpu1),
    _stats_ii_subquery!(_stats_cpu2),
    _stats_ii_subquery!(_stats_cpu3)
  ),
  ()
) as ii
JOIN _stats_cpu0 ON _stats_cpu0._auto_id = ii.id_0
JOIN _stats_cpu1 ON _stats_cpu1._auto_id = ii.id_1
JOIN _stats_cpu2 ON _stats_cpu2._auto_id = ii.id_2
JOIN _stats_cpu3 ON _stats_cpu3._auto_id = ii.id_3;

CREATE PERFETTO TABLE _stats_cpu01234567 AS
SELECT
  ii.ts,
  ii.dur,
  cpu0_curve, freq_0, idle_0,
  cpu1_curve, freq_1, idle_1,
  cpu2_curve, freq_2, idle_2,
  cpu3_curve, freq_3, idle_3,
  cpu4_curve, freq_4, idle_4, policy_4,
  cpu5_curve, freq_5, idle_5, policy_5,
  cpu6_curve, freq_6, idle_6, policy_6,
  cpu7_curve, freq_7, idle_7, policy_7
FROM _interval_intersect!(
  (
    _stats_ii_subquery!(_stats_cpu0123),
    _stats_ii_subquery!(_stats_cpu4),
    _stats_ii_subquery!(_stats_cpu5),
    _stats_ii_subquery!(_stats_cpu6),
    _stats_ii_subquery!(_stats_cpu7)
  ),
  ()
) as ii
JOIN _stats_cpu0123 ON _stats_cpu0123._auto_id = ii.id_0
JOIN _stats_cpu4 ON _stats_cpu4._auto_id = ii.id_1
JOIN _stats_cpu5 ON _stats_cpu5._auto_id = ii.id_2
JOIN _stats_cpu6 ON _stats_cpu6._auto_id = ii.id_3
JOIN _stats_cpu7 ON _stats_cpu7._auto_id = ii.id_4;

-- get suspend resume state as logged by ftrace.
CREATE PERFETTO TABLE _suspend_slice AS
SELECT
  ts, dur, TRUE AS suspended
FROM slice
WHERE name GLOB "timekeeping_freeze(0)";

-- Combine suspend information with CPU idle and frequency system states.
CREATE VIRTUAL TABLE _idle_freq_suspend_slice
USING
  SPAN_OUTER_JOIN(_stats_cpu01234567, _suspend_slice);

-- Combine system state so that it has idle, freq, and L3 hit info.
CREATE VIRTUAL TABLE _idle_freq_l3_hit_slice
USING
  SPAN_OUTER_JOIN(_idle_freq_suspend_slice, _arm_l3_hit_rate);

-- Combine system state so that it has idle, freq, L3 hit, and L3 miss info.
CREATE VIRTUAL TABLE _idle_freq_l3_hit_l3_miss_slice
USING
  SPAN_OUTER_JOIN(_idle_freq_l3_hit_slice, _arm_l3_miss_rate);
