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

INCLUDE PERFETTO MODULE wattson.curves_utils;
INCLUDE PERFETTO MODULE wattson.system_state;

CREATE PERFETTO TABLE _other_cpu_independent
AS
SELECT
  ts,
  dur,
  idle_0,
  idle_1,
  idle_2,
  idle_3,
  idle_4,
  idle_5,
  idle_6,
  idle_7,
  freq_0,
  freq_1,
  freq_2,
  freq_3,
  freq_4,
  freq_5,
  freq_6,
  freq_7,
  policy_4,
  policy_5,
  policy_6,
  policy_7,
  -- If suspended, then automatically zero
  IIF(suspended, 0, _get_curve_1d(policy_0, freq_0, idle_0)) as cpu0_curve,
  IIF(suspended, 0, _get_curve_1d(policy_1, freq_1, idle_1)) as cpu1_curve,
  IIF(suspended, 0, _get_curve_1d(policy_2, freq_2, idle_2)) as cpu2_curve,
  IIF(suspended, 0, _get_curve_1d(policy_3, freq_3, idle_3)) as cpu3_curve,
  IIF(suspended, 0, _get_curve_1d(policy_4, freq_4, idle_4)) as cpu4_curve,
  IIF(suspended, 0, _get_curve_1d(policy_5, freq_5, idle_5)) as cpu5_curve,
  IIF(suspended, 0, _get_curve_1d(policy_6, freq_6, idle_6)) as cpu6_curve,
  IIF(suspended, 0, _get_curve_1d(policy_7, freq_7, idle_7)) as cpu7_curve,
  -- Data needed to calculator static info
  IIF(idle_4 = -1, _get_static_curve(freq_0, policy_4, freq_4), -1) as cpu4_static,
  IIF(idle_5 = -1, _get_static_curve(freq_0, policy_5, freq_5), -1) as cpu5_static,
  IIF(idle_6 = -1, _get_static_curve(freq_0, policy_6, freq_6), -1) as cpu6_static,
  IIF(idle_7 = -1, _get_static_curve(freq_0, policy_7, freq_7), -1) as cpu7_static,
  IIF(
    suspended,
    1,
    MIN(
      IFNULL(idle_0, 1),
      IFNULL(idle_1, 1),
      IFNULL(idle_2, 1),
      IFNULL(idle_3, 1)
    )
  ) as static_idle_state,
  l3_hit_count,
  l3_miss_count
FROM wattson_system_states;

-- Find the CPU state creating the max vote
CREATE PERFETTO TABLE _get_max_vote
AS
WITH max_power_tbl AS (
  SELECT
    *,
    -- Indicates if all CPUs are in deep idle
    MIN(
      static_idle_state,
      IFNULL(idle_4, 1),
      IFNULL(idle_5, 1),
      IFNULL(idle_6, 1),
      IFNULL(idle_7, 1)
    ) as idle_all,
    -- only consider contribution if CPU is active
    MAX(
      cpu4_static,
      cpu5_static,
      cpu6_static,
      cpu7_static
    ) as max_static_vote
  FROM _other_cpu_independent
)
SELECT
  *,
  CASE max_static_vote
    WHEN -1 THEN _get_min_freq_vote()
    WHEN cpu4_static THEN freq_4
    WHEN cpu5_static THEN freq_5
    WHEN cpu6_static THEN freq_6
    WHEN cpu7_static THEN freq_7
    ELSE 400000
  END max_freq_vote,
  CASE max_static_vote
    WHEN -1 THEN _get_min_policy_vote()
    WHEN cpu4_static THEN policy_4
    WHEN cpu5_static THEN policy_5
    WHEN cpu6_static THEN policy_6
    WHEN cpu7_static THEN policy_7
    ELSE 4
  END max_policy_vote
FROM max_power_tbl;

CREATE PERFETTO TABLE _system_state_curves
AS
SELECT
  ts,
  dur,
  -- If unable to find 1D in LUT, then search in 2D LUT
  IFNULL(
    cpu0_curve,
    _get_curve_2d(freq_0, max_policy_vote, max_freq_vote, idle_0)
  ) as cpu0_curve,
  IFNULL(
    cpu1_curve,
    _get_curve_2d(freq_1, max_policy_vote, max_freq_vote, idle_1)
  ) as cpu1_curve,
  IFNULL(
    cpu2_curve,
    _get_curve_2d(freq_2, max_policy_vote, max_freq_vote, idle_2)
  ) as cpu2_curve,
  IFNULL(
    cpu3_curve,
    _get_curve_2d(freq_3, max_policy_vote, max_freq_vote, idle_3)
  ) as cpu3_curve,
  IFNULL(cpu4_curve, 0.0) as cpu4_curve,
  IFNULL(cpu5_curve, 0.0) as cpu5_curve,
  IFNULL(cpu6_curve, 0.0) as cpu6_curve,
  IFNULL(cpu7_curve, 0.0) as cpu7_curve,
  -- Assumption that L3 freq is equal to freq_0
  _get_curve_l3(freq_0, max_policy_vote, max_freq_vote, TRUE) as l3_hit,
  _get_curve_l3(freq_0, max_policy_vote, max_freq_vote, FALSE) as l3_miss,
  -- Do not consider L3 if all CPUs are in deep idle
  IIF(idle_all = 1, 0, l3_hit_count) as l3_hit_count,
  IIF(idle_all = 1, 0, l3_miss_count) as l3_miss_count,
  IIF(
    static_idle_state = 1,
    0,
    _get_static_curve(freq_0, max_policy_vote, max_freq_vote)
  ) as static_curve
FROM _get_max_vote;

-- Wattson's estimated usage of the system, split out into cluster based on the
-- natural grouping of the hardware.
CREATE PERFETTO TABLE wattson_per_policy(
  -- Starting timestamp of the slice
  ts LONG,
  -- Duration of the slice
  dur INT,
  -- Total L3 usage during this slice
  l3 FLOAT,
  -- Total policy0 usage during this slice
  policy0 FLOAT,
  -- Total policy4 usage during this slice
  policy4 FLOAT,
  -- Total policy6 usage during this slice
  policy6 FLOAT
)
AS
SELECT
  ts,
  dur,
  _calc_l3(
    IFNULL(l3_hit * l3_hit_count, 0.0),
    IFNULL(l3_miss * l3_miss_count, 0.0)
  ) as l3,
  _calc_4curves(
    dur,
    IFNULL(cpu0_curve, 0.0),
    IFNULL(cpu1_curve, 0.0),
    IFNULL(cpu2_curve, 0.0),
    IFNULL(cpu3_curve, 0.0),
    IFNULL(static_curve, 0.0)
  ) as policy0,
  _calc_2curves(
    dur, cpu4_curve, cpu5_curve
  ) as policy4,
  _calc_2curves(
    dur, cpu6_curve, cpu7_curve
  ) as policy6
FROM _system_state_curves;

CREATE PERFETTO TABLE _wattson_entire_trace
AS
WITH _individual_totals AS (
  SELECT
    SUM(l3) / 1000000 as total_l3,
    SUM(policy0) / 1000000000 as total_policy0,
    SUM(policy4) / 1000000000 as total_policy4,
    SUM(policy6) / 1000000000 as total_policy6
  FROM wattson_per_policy
  )
SELECT
  ROUND(total_l3, 2) as total_l3,
  ROUND(total_policy0, 2) total_policy0,
  ROUND(total_policy4, 2) total_policy4,
  ROUND(total_policy6, 2) total_policy6,
  ROUND(total_l3 + total_policy0 + total_policy4 + total_policy6, 2) as total
FROM _individual_totals;

