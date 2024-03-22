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
INCLUDE PERFETTO MODULE wattson.arm_dsu;
INCLUDE PERFETTO MODULE wattson.cpu_freq;
INCLUDE PERFETTO MODULE wattson.cpu_idle;
INCLUDE PERFETTO MODULE wattson.default_attributes;

-- Combines idle and freq tables of all CPUs to create system state.
CREATE VIRTUAL TABLE wattson_idle_and_freq
USING
  SPAN_JOIN(wattson_freq_all, wattson_idle_all);

-- get suspend resume state as logged by ftrace.
CREATE PERFETTO VIEW wattson_ftrace_suspend(
  -- Timestamp where suspend starts.
  ts LONG,
  -- Duration of suspend period.
  dur LONG,
  -- Flag to indicate system is suspended.
  suspended INT
)
AS
SELECT
  ts,
  dur,
  1 AS suspended
FROM slice
WHERE name GLOB "timekeeping_freeze*";

-- Combine suspend information with CPU idle and frequency system states.
CREATE VIRTUAL TABLE wattson_idle_freq_suspend
USING
  SPAN_OUTER_JOIN(wattson_idle_and_freq, wattson_ftrace_suspend);

-- Add extra column indicating that idle and frequency info are present before
-- SPAN_JOIN with the DSU PMU counters.
CREATE PERFETTO VIEW wattson_idle_freq(
  -- Timestamp of the current system state.
  ts LONG,
  -- Duration in nanoseconds of the current system state.
  dur INT,
  -- Frequency of CPU0.
  freq_0 INT,
  -- Idle state of CPU0.
  idle_0 INT,
  -- Frequency of CPU1.
  freq_1 INT,
  -- Idle state of CPU1.
  idle_1 INT,
  -- Frequency of CPU2.
  freq_2 INT,
  -- Idle state of CPU2.
  idle_2 INT,
  -- Frequency of CPU3.
  freq_3 INT,
  -- Idle state of CPU3.
  idle_3 INT,
  -- Frequency of CPU4.
  freq_4 INT,
  -- Idle state of CPU4.
  idle_4 INT,
  -- Frequency of CPU5.
  freq_5 INT,
  -- Idle state of CPU5.
  idle_5 INT,
  -- Frequency of CPU6.
  freq_6 INT,
  -- Idle state of CPU6.
  idle_6 INT,
  -- Frequency of CPU7.
  freq_7 INT,
  -- Idle state of CPU7.
  idle_7 INT,
  -- Flag indicating if system state is suspended.
  suspended INT,
  -- Flag indicating if system state has idle info.
  has_idle_freq BOOL
)
AS
SELECT *, TRUE AS has_idle_freq
FROM wattson_idle_freq_suspend
WHERE freq_0 GLOB '*[0-9]*';

-- Combine system state so that it has idle, freq, and DDR info.
CREATE VIRTUAL TABLE wattson_idle_freq_ddr
USING
  SPAN_OUTER_JOIN(wattson_idle_freq, wattson_ddr_rate);

-- Combine system state so that it has idle, freq, DDR, and L3 info.
CREATE VIRTUAL TABLE wattson_idle_freq_ddr_l3
USING
  SPAN_OUTER_JOIN(wattson_idle_freq_ddr, wattson_l3_rate);

-- Create time window from wrapper table or uses entire trace by default.
CREATE PERFETTO VIEW wattson_time_window(
  -- Timestamp in ns of window of interest.
  ts LONG,
  -- Duration in ns of window of interest.
  dur INT
)
AS
SELECT
  -- Start time of the window of interest.
  CAST(start_time_ns as integer) AS ts,
  -- Duration of the window of interest.
  CAST(dur_ns as integer) AS dur
FROM wattson_run_specific_attributes;

-- Final table that is cut off to fit within the requested time window.
CREATE VIRTUAL TABLE wattson_idle_freq_ddr_l3_window
USING SPAN_JOIN(wattson_idle_freq_ddr_l3, wattson_time_window);

-- Create final table of system states needed for Wattson to estimate energy.
CREATE PERFETTO VIEW wattson_system_states(
  -- Duration in nanoseconds of the current system state.
  duration INT,
  -- Number of L3 accesses in this system state.
  l3_count INT,
  -- Number of DDR accesses in this system state.
  ddr_count INT,
  -- Frequency of CPU0.
  freq_0 INT,
  -- Idle state of CPU0.
  idle_0 INT,
  -- Frequency of CPU1.
  freq_1 INT,
  -- Idle state of CPU1.
  idle_1 INT,
  -- Frequency of CPU2.
  freq_2 INT,
  -- Idle state of CPU2.
  idle_2 INT,
  -- Frequency of CPU3.
  freq_3 INT,
  -- Idle state of CPU3.
  idle_3 INT,
  -- Frequency of CPU4.
  freq_4 INT,
  -- Idle state of CPU4.
  idle_4 INT,
  -- Frequency of CPU5.
  freq_5 INT,
  -- Idle state of CPU5.
  idle_5 INT,
  -- Frequency of CPU6.
  freq_6 INT,
  -- Idle state of CPU6.
  idle_6 INT,
  -- Frequency of CPU7.
  freq_7 INT,
  -- Idle state of CPU7.
  idle_7 INT,
  -- Flag indicating if system state is suspended.
  suspended INT
)
AS
WITH
  -- Convert rate to counts, which can be an arbitrary size after SPAN_JOIN.
  precise_counts AS (
    SELECT
      -- Retain all previous columns.
      *,
      -- Number of DDR counts in this system state.
      round(dur * ddr_count_per_ns, 0) AS ddr_count,
      -- Number of L3 counts in this system state.
      round(dur * l3_count_per_ns, 0) AS l3_count
    FROM wattson_idle_freq_ddr_l3_window
    WHERE has_idle_freq IS NOT NULL
  )
SELECT
  sum(dur) AS duration,
  -- Number of l3 accesses in this system state.
  IFNULL(CAST(SUM(l3_count) as integer), 0) AS l3_count,
  -- Number of DDR accesses in this system state.
  IFNULL(CAST(SUM(ddr_count) as integer), 0) AS ddr_count,
  -- Frequency of CPU0 in this system state.
  freq_0,
  idle_0,
  freq_1,
  idle_1,
  freq_2,
  idle_2,
  freq_3,
  idle_3,
  freq_4,
  idle_4,
  freq_5,
  idle_5,
  freq_6,
  idle_6,
  freq_7,
  idle_7,
  IFNULL(suspended, 0) as suspended
FROM precise_counts
-- Needs to be at least 1us to reduce inconsequential rows.
WHERE dur > 1000
GROUP BY
  freq_0, idle_0, freq_1, idle_1, freq_2, idle_2, freq_3, idle_3, freq_4,
  idle_4, freq_5, idle_5, freq_6, idle_6, freq_7, idle_7, suspended
ORDER BY duration DESC;

