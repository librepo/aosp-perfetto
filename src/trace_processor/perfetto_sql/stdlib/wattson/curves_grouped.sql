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

INCLUDE PERFETTO MODULE wattson.curves_ungrouped;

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
  IFNULL(l3_hit_value, 0.0) +
  IFNULL(l3_miss_value, 0.0) as l3,
  dur * (IFNULL(cpu0_curve, 0.0) + IFNULL(cpu1_curve, 0.0) + static_curve +
         IFNULL(cpu2_curve, 0.0) + IFNULL(cpu3_curve, 0.0)) as policy0,
  dur * (cpu4_curve + cpu5_curve) as policy4,
  dur * (cpu6_curve + cpu7_curve) as policy6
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
  ROUND(total_policy0, 2) as total_policy0,
  ROUND(total_policy4, 2) as total_policy4,
  ROUND(total_policy6, 2) as total_policy6,
  ROUND(total_l3 + total_policy0 + total_policy4 + total_policy6, 2) as total
FROM _individual_totals;

