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
  freq_0,
  freq_1,
  freq_2,
  freq_3,
  freq_4,
  freq_5,
  freq_6,
  freq_7,
  IIF(suspended, 0, _get_curve_1d(0, freq_0, idle_0)) as cpu0_curve,
  IIF(suspended, 0, _get_curve_1d(1, freq_1, idle_1)) as cpu1_curve,
  IIF(suspended, 0, _get_curve_1d(2, freq_2, idle_2)) as cpu2_curve,
  IIF(suspended, 0, _get_curve_1d(3, freq_3, idle_3)) as cpu3_curve,
  IIF(suspended, 0, _get_curve_1d(4, freq_4, idle_4)) as cpu4_curve,
  IIF(suspended, 0, _get_curve_1d(5, freq_5, idle_5)) as cpu5_curve,
  IIF(suspended, 0, _get_curve_1d(6, freq_6, idle_6)) as cpu6_curve,
  IIF(suspended, 0, _get_curve_1d(7, freq_7, idle_7)) as cpu7_curve,
  MIN(
    IFNULL(idle_0, 1),
    IFNULL(idle_1, 1),
    IFNULL(idle_2, 1),
    IFNULL(idle_3, 1),
    IFNULL(idle_4, 1),
    IFNULL(idle_5, 1),
    IFNULL(idle_6, 1),
    IFNULL(idle_7, 1)
  ) as idle_all
FROM wattson_system_states;

-- Find the CPU state creating the max vote
CREATE PERFETTO TABLE _get_max_vote
AS
WITH max_power_tbl AS MATERIALIZED (
  SELECT
    *,
    MAX(
      COALESCE(cpu4_curve, 0),
      COALESCE(cpu5_curve, 0),
      COALESCE(cpu6_curve, 0),
      COALESCE(cpu7_curve, 0)
    ) as max_power
  FROM _other_cpu_independent
)
SELECT
  *,
  CASE max_power
    WHEN cpu4_curve THEN freq_4
    WHEN cpu5_curve THEN freq_5
    WHEN cpu6_curve THEN freq_6
    WHEN cpu7_curve THEN freq_7
    ELSE NULL
  END max_freq_vote,
  CASE max_power
    WHEN cpu4_curve THEN 4
    WHEN cpu5_curve THEN 5
    WHEN cpu6_curve THEN 6
    WHEN cpu7_curve THEN 7
    ELSE NULL
  END max_cpu_vote
FROM max_power_tbl;

CREATE PERFETTO TABLE _system_state_curves
AS
SELECT
  ts,
  dur,
  IFNULL(cpu0_curve, _get_curve_2d(freq_0, max_cpu_vote, max_freq_vote, idle_0)) as cpu0_curve,
  IFNULL(cpu1_curve, _get_curve_2d(freq_1, max_cpu_vote, max_freq_vote, idle_1)) as cpu1_curve,
  IFNULL(cpu2_curve, _get_curve_2d(freq_2, max_cpu_vote, max_freq_vote, idle_2)) as cpu2_curve,
  IFNULL(cpu3_curve, _get_curve_2d(freq_3, max_cpu_vote, max_freq_vote, idle_3)) as cpu3_curve,
  cpu4_curve,
  cpu5_curve,
  cpu6_curve,
  cpu7_curve,
  -- assumption that L3 freq is equal to freq_0
  _get_curve_l3(freq_0, max_cpu_vote, max_freq_vote, TRUE) as l3_hit,
  _get_curve_l3(freq_0, max_cpu_vote, max_freq_vote, FALSE) as l3_miss,
  IIF(idle_all = 1, 0, _get_static_curve(freq_0, max_cpu_vote, max_freq_vote)) as static_curve
FROM _get_max_vote;
