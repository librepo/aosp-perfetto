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

INCLUDE PERFETTO MODULE wattson.curves.ungrouped;

-- The most basic components of Wattson, all normalized to be in mW on a per
-- system state basis
CREATE PERFETTO TABLE _system_state_mw
AS
SELECT
  ts,
  dur,
  cpu0_curve as cpu0_mw,
  cpu1_curve as cpu1_mw,
  cpu2_curve as cpu2_mw,
  cpu3_curve as cpu3_mw,
  cpu4_curve as cpu4_mw,
  cpu5_curve as cpu5_mw,
  cpu6_curve as cpu6_mw,
  cpu7_curve as cpu7_mw,
  -- LUT for l3 is scaled by 10^6 to save resolution and in units of kWs. Scale
  -- this by 10^3 so when divided by ns, result is in units of mW
  (
    (
      IFNULL(l3_hit_value, 0) + IFNULL(l3_miss_value, 0)
    ) * 1000 / dur
  ) + static_curve as dsu_scu_mw
FROM _system_state_curves;

-- CPU specific slices for power
CREATE PERFETTO TABLE _wattson_cpu0_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu0_mw
  SELECT
    ts,
    dur,
    cpu0_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu0_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu0_mw
FROM sequences
GROUP BY cpu0_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_cpu1_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu1_mw
  SELECT
    ts,
    dur,
    cpu1_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu1_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu1_mw
FROM sequences
GROUP BY cpu1_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_cpu2_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu2_mw
  SELECT
    ts,
    dur,
    cpu2_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu2_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu2_mw
FROM sequences
GROUP BY cpu2_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_cpu3_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu3_mw
  SELECT
    ts,
    dur,
    cpu3_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu3_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu3_mw
FROM sequences
GROUP BY cpu3_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_cpu4_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu4_mw
  SELECT
    ts,
    dur,
    cpu4_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu4_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu4_mw
FROM sequences
GROUP BY cpu4_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_cpu5_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu5_mw
  SELECT
    ts,
    dur,
    cpu5_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu5_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu5_mw
FROM sequences
GROUP BY cpu5_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_cpu6_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu6_mw
  SELECT
    ts,
    dur,
    cpu6_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu6_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu6_mw
FROM sequences
GROUP BY cpu6_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_cpu7_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same cpu7_mw
  SELECT
    ts,
    dur,
    cpu7_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY cpu7_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, cpu7_mw
FROM sequences
GROUP BY cpu7_mw, sequence
ORDER by ts;

CREATE PERFETTO TABLE _wattson_dsu_scu_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices with same dsu_scu_mw
  SELECT
    ts,
    dur,
    dsu_scu_mw,
    ROW_NUMBER() OVER (ORDER BY ts) -
    ROW_NUMBER() OVER (PARTITION BY dsu_scu_mw ORDER BY ts) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, dsu_scu_mw
FROM sequences
GROUP BY dsu_scu_mw, sequence
ORDER by ts;

