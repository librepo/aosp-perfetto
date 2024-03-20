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

-- Combines idle and freq tables with all CPUs in the system to create unique system states in time.
DROP TABLE IF EXISTS wattson_idle_and_freq;
CREATE VIRTUAL TABLE wattson_idle_and_freq
USING
  SPAN_JOIN(wattson_freq_all, wattson_idle_all);

-- get suspend resume state as logged by ftrace.
DROP VIEW IF EXISTS wattson_ftrace_suspend;
CREATE PERFETTO VIEW wattson_ftrace_suspend
AS
SELECT
  -- Timestamp where suspend starts.
  ts,
  -- Duration of suspend period.
  dur,
  -- Flag to indicate system is suspended.
  1 AS suspended
FROM slice
WHERE name LIKE "timekeeping_freeze%";

-- Combine suspend information with CPU idle and frequency system states.
DROP TABLE IF EXISTS wattson_idle_freq_suspend;
CREATE VIRTUAL TABLE wattson_idle_freq_suspend
USING
  SPAN_OUTER_JOIN(wattson_idle_and_freq, wattson_ftrace_suspend);

-- Add extra column indicating that idle and frequency info are present before SPAN_JOIN with
-- the DSU PMU counters.
DROP VIEW IF EXISTS wattson_idle_freq;
CREATE PERFETTO VIEW wattson_idle_freq
AS
SELECT *, TRUE AS has_idle_freq
FROM wattson_idle_freq_suspend
WHERE freq_0 GLOB '*[0-9]*';

-- Combine system state so that it has idle, freq, and DDR info.
DROP TABLE IF EXISTS wattson_idle_freq_ddr;
CREATE VIRTUAL TABLE wattson_idle_freq_ddr
USING
  SPAN_OUTER_JOIN(wattson_idle_freq, wattson_ddr_rate);

-- Combine system state so that it has idle, freq, DDR, and L3 info.
DROP TABLE IF EXISTS wattson_idle_freq_ddr_l3;
CREATE VIRTUAL TABLE wattson_idle_freq_ddr_l3
USING
  SPAN_OUTER_JOIN(wattson_idle_freq_ddr, wattson_l3_rate);

-- Create time window from wrapper table or uses entire trace by default.
CREATE OR REPLACE PERFETTO VIEW wattson_time_window
AS
SELECT
  -- Start time of the window of interest.
  CAST(start_time_ns as integer) AS ts,
  -- Duration of the window of interest.
  CAST(dur_ns as integer) AS dur
FROM wattson_run_specific_attributes;

-- Final table that is cut off to fit within the requested time window.
DROP TABLE IF EXISTS wattson_idle_freq_ddr_l3_window;
CREATE VIRTUAL TABLE wattson_idle_freq_ddr_l3_window
USING SPAN_JOIN(wattson_idle_freq_ddr_l3, wattson_time_window);

-- Create final table of system states needed for Wattson to estimate energy.
DROP VIEW IF EXISTS wattson_system_states;
CREATE PERFETTO VIEW wattson_system_states
AS
WITH
  -- Convert rate to counts based on the duration, which can be an arbitrary size after SPAN_JOIN.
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
  -- Duration spent in this system state.
  sum(dur) AS duration,
  -- Number of l3 accesses in this system state.
  IFNULL(CAST(SUM(l3_count) as integer), 0) AS l3_count,
  -- Number of DDR accesses in this system state.
  IFNULL(CAST(SUM(ddr_count) as integer), 0) AS ddr_count,
  -- Frequency of CPU0 in this system state.
  freq_0,
  -- Idle state of CPU0 in this system state.
  idle_0,
  -- Frequency of CPU1 in this system state.
  freq_1,
  -- Idle state of CPU1 in this system state.
  idle_1,
  -- Frequency of CPU2 in this system state.
  freq_2,
  -- Idle state of CPU2 in this system state.
  idle_2,
  -- Frequency of CPU3 in this system state.
  freq_3,
  -- Idle state of CPU3 in this system state.
  idle_3,
  -- Frequency of CPU4 in this system state.
  freq_4,
  -- Idle state of CPU4 in this system state.
  idle_4,
  -- Frequency of CPU5 in this system state.
  freq_5,
  -- Idle state of CPU5 in this system state.
  idle_5,
  -- Frequency of CPU6 in this system state.
  freq_6,
  -- Idle state of CPU6 in this system state.
  idle_6,
  -- Frequency of CPU7 in this system state.
  freq_7,
  -- Idle state of CPU7 in this system state.
  idle_7,
  -- Flag indicating if system state is suspended or resumed.
  IFNULL(suspended, 0) as suspended
FROM precise_counts
-- Needs to be at least 1us to reduce inconsequential rows.
WHERE dur > 1000
GROUP BY
  freq_0, idle_0, freq_1, idle_1, freq_2, idle_2, freq_3, idle_3, freq_4, idle_4, freq_5, idle_5,
  freq_6, idle_6, freq_7, idle_7, suspended
ORDER BY duration DESC;

