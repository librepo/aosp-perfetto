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

INCLUDE PERFETTO MODULE linux.cpu.frequency;
INCLUDE PERFETTO MODULE wattson.cpu_idle;
INCLUDE PERFETTO MODULE wattson.curves.utils;
INCLUDE PERFETTO MODULE wattson.device_infos;

-- Get first ever CPU transition, regardless of if a freq or idle transition
CREATE PERFETTO TABLE _first_cpu_timestamp AS
WITH
  first_cpu_freq_timestamp AS (
    SELECT ts
    FROM cpu_frequency_counters
    LIMIT 1
  ),
  first_cpu_idle_timestamp AS (
    SELECT ts
    FROM cpu_idle_counters
    LIMIT 1
  )
SELECT
  min(ci.ts, cf.ts) as min_ts
FROM first_cpu_freq_timestamp as cf, first_cpu_idle_timestamp as ci;

-- CPU frequency transitions prepended with NULL states to the nominal table
CREATE PERFETTO TABLE _cpu_freq
AS
WITH
  -- Get first freq transition per CPU
  first_cpu_freq_slices AS (
    SELECT ts, cpu FROM cpu_frequency_counters
    GROUP BY cpu
    ORDER by ts ASC
  )
SELECT
  -- Construct slices from first cpu ts up to first freq event for each cpu
  cpu_ts.min_ts as ts,
  first_slices.ts - cpu_ts.min_ts as dur,
  first_slices.cpu,
  d_map.policy,
  NULL as freq
FROM first_cpu_freq_slices as first_slices, _first_cpu_timestamp as cpu_ts
JOIN _dev_cpu_policy_map as d_map
ON first_slices.cpu = d_map.cpu
UNION ALL
SELECT
  ts,
  dur,
  cf.cpu,
  d_map.policy,
  freq
FROM cpu_frequency_counters as cf
JOIN _dev_cpu_policy_map as d_map
ON cf.cpu = d_map.cpu;

-- Combines idle and freq tables of all CPUs to create system state.
CREATE VIRTUAL TABLE _idle_freq
USING
  SPAN_OUTER_JOIN(
    _cpu_freq partitioned cpu, _adjusted_deep_idle partitioned cpu
  );

-- Add extra column indicating that frequency info are present
CREATE PERFETTO TABLE _valid_window
AS
WITH window_start AS (
  SELECT ts as start_ts
  FROM _idle_freq
  WHERE cpu = 0 and freq GLOB '*[0-9]*'
  ORDER BY ts ASC
  LIMIT 1
),
window_end AS (
  SELECT ts + dur as end_ts
  FROM cpu_frequency_counters
  ORDER by ts DESC
  LIMIT 1
)
SELECT
  start_ts as ts,
  end_ts - start_ts as dur
FROM window_start, window_end;

CREATE VIRTUAL TABLE _idle_freq_filtered
USING
  SPAN_JOIN(_valid_window, _idle_freq);

-- Start matching split CPUs with curves
CREATE PERFETTO TABLE _idle_freq_materialized
AS
SELECT
  iff.ts, iff.dur, iff.cpu, iff.policy, iff.freq, iff.idle, lut.curve_value
FROM _idle_freq_filtered iff
-- Left join since some CPUs may only match the 2D LUT
LEFT JOIN _filtered_curves_1d lut ON
  iff.policy = lut.policy AND
  iff.freq = lut.freq_khz AND
  iff.idle = lut.idle;

CREATE PERFETTO MACRO _stats03_table_subquery(
  cpu Expr, curve_col ColumnName, freq_col ColumnName, idle_col ColumnName
)
RETURNS TableOrSubquery AS (
  SELECT
    ts,
    dur,
    curve_value as $curve_col,
    freq as $freq_col,
    idle as $idle_col
  FROM _idle_freq_materialized
  WHERE cpu = $cpu
);

CREATE PERFETTO MACRO _stats47_table_subquery(
  cpu Expr,
  policy_col ColumnName,
  curve_col ColumnName,
  freq_col ColumnName,
  idle_col ColumnName
)
RETURNS TableOrSubquery AS (
  SELECT
    ts,
    dur,
    policy AS $policy_col,
    curve_value as $curve_col,
    freq as $freq_col,
    idle as $idle_col
  FROM _idle_freq_materialized
  WHERE cpu = $cpu
);

CREATE PERFETTO TABLE _stats_cpu0 AS
SELECT * FROM _stats03_table_subquery!(0, cpu0_curve, freq_0, idle_0);

CREATE PERFETTO TABLE _stats_cpu1 AS
SELECT * FROM _stats03_table_subquery!(1, cpu1_curve, freq_1, idle_1);

CREATE PERFETTO TABLE _stats_cpu2 AS
SELECT * FROM _stats03_table_subquery!(2, cpu2_curve, freq_2, idle_2);

CREATE PERFETTO TABLE _stats_cpu3 AS
SELECT * FROM _stats03_table_subquery!(3, cpu3_curve, freq_3, idle_3);

CREATE PERFETTO TABLE _stats_cpu4 AS
SELECT * FROM _stats47_table_subquery!(4, policy_4, cpu4_curve, freq_4, idle_4);

CREATE PERFETTO TABLE _stats_cpu5 AS
SELECT * FROM _stats47_table_subquery!(5, policy_5, cpu5_curve, freq_5, idle_5);

CREATE PERFETTO TABLE _stats_cpu6 AS
SELECT * FROM _stats47_table_subquery!(6, policy_6, cpu6_curve, freq_6, idle_6);

CREATE PERFETTO TABLE _stats_cpu7 AS
SELECT * FROM _stats47_table_subquery!(7, policy_7, cpu7_curve, freq_7, idle_7);
