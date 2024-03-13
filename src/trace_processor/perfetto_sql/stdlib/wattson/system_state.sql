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

-- device_specific_values that will be changed by wattson.py based on the devices
DROP VIEW IF EXISTS wattson_device_specific_values;
CREATE PERFETTO VIEW wattson_device_specific_values
AS
SELECT
  0 AS CPU0_deep_idle_offset_ns,
  0 AS CPU1_deep_idle_offset_ns,
  0 AS CPU2_deep_idle_offset_ns,
  0 AS CPU3_deep_idle_offset_ns,
  0 AS CPU4_deep_idle_offset_ns,
  0 AS CPU5_deep_idle_offset_ns,
  0 AS CPU6_deep_idle_offset_ns,
  0 AS CPU7_deep_idle_offset_ns;

-- Gets all the cpu frequency slices.
DROP VIEW IF EXISTS wattson_sp_freq;
CREATE PERFETTO VIEW wattson_sp_freq
AS
SELECT
  -- Timestamp of the frequency change.
  ts,
  -- Duration of the current frequency before the next frequency change.
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  -- The current CPU being described.
  cpu,
  -- Frequency in kHz.
  CAST(value AS integer) AS freq
FROM counter
JOIN cpu_counter_track
  ON counter.track_id = cpu_counter_track.id
WHERE cpu_counter_track.name = 'cpufreq';

-- Gets all the cpu idle slices with additional info for determining deep idle time offset.
DROP VIEW IF EXISTS wattson_idle_states;
CREATE PERFETTO VIEW wattson_idle_states
AS
SELECT
  -- Timestamp of the current idle state transition.
  ts,
  -- Duration of the current idle state before the next idle state transistion.
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  -- Timestamp of the next idle state change.
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) AS ts_next,
  -- CPU that corresponds to the current idle state.
  cpu,
  -- Previous idle state before the current idle state.
  lag(CAST(CASE WHEN value = 4294967295 THEN -1 ELSE value END AS integer))
    OVER (PARTITION BY track_id ORDER BY ts) AS idle_prev,
  -- Current idle state.
  CAST(CASE WHEN value = 4294967295 THEN -1 ELSE value END AS integer) AS idle
FROM counter
JOIN cpu_counter_track
  ON counter.track_id = cpu_counter_track.id
WHERE cpu_counter_track.name = 'cpuidle';

-- Adjust duration of active portion to be slightly longer to account for overhead cost of
-- transitioning out of deep idle. This is done because the device is active and consuming power for
-- longer then the logs actually report.
-- adjust deep idle offset for CPU0
DROP VIEW IF EXISTS wattson_idle_0;
CREATE PERFETTO VIEW wattson_idle_0
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU0_deep_idle_offset_ns
                THEN ts + CPU0_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 0
  )
SELECT
  -- Idle state of CPU0.
  idle AS idle_0,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU1
DROP VIEW IF EXISTS wattson_idle_1;
CREATE PERFETTO VIEW wattson_idle_1
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU1_deep_idle_offset_ns
                THEN ts + CPU1_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 1
  )
SELECT
  -- Idle state of CPU1.
  idle AS idle_1,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU2
DROP VIEW IF EXISTS wattson_idle_2;
CREATE PERFETTO VIEW wattson_idle_2
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU2_deep_idle_offset_ns
                THEN ts + CPU2_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 2
  )
SELECT
  -- Idle state of CPU2.
  idle AS idle_2,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU3
DROP VIEW IF EXISTS wattson_idle_3;
CREATE PERFETTO VIEW wattson_idle_3
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU3_deep_idle_offset_ns
                THEN ts + CPU3_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 3
  )
SELECT
  -- Idle state of CPU3.
  idle AS idle_3,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU4
DROP VIEW IF EXISTS wattson_idle_4;
CREATE PERFETTO VIEW wattson_idle_4
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU4_deep_idle_offset_ns
                THEN ts + CPU4_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 4
  )
SELECT
  -- Idle state of CPU4.
  idle AS idle_4,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU5
DROP VIEW IF EXISTS wattson_idle_5;
CREATE PERFETTO VIEW wattson_idle_5
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU5_deep_idle_offset_ns
                THEN ts + CPU5_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 5
  )
SELECT
  -- Idle state of CPU5.
  idle AS idle_5,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU6
DROP VIEW IF EXISTS wattson_idle_6;
CREATE PERFETTO VIEW wattson_idle_6
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU6_deep_idle_offset_ns
                THEN ts + CPU6_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 6
  )
SELECT
  -- Idle state of CPU6.
  idle AS idle_6,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU7
DROP VIEW IF EXISTS wattson_idle_7;
CREATE PERFETTO VIEW wattson_idle_7
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
      CASE
        WHEN idle_prev = -1 AND idle = 1
          THEN
            CASE
              WHEN ts_next - ts > CPU7_deep_idle_offset_ns
                THEN ts + CPU7_deep_idle_offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 7
  )
SELECT
  -- Idle state of CPU7.
  idle AS idle_7,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- Frequency and frequency transition information of CPU0
DROP VIEW IF EXISTS wattson_freq_0;
CREATE PERFETTO VIEW wattson_freq_0
AS
SELECT ts, dur, freq AS freq_0 FROM wattson_sp_freq WHERE cpu = 0;

-- Frequency and frequency transition information of CPU1
DROP VIEW IF EXISTS wattson_freq_1;
CREATE PERFETTO VIEW wattson_freq_1
AS
SELECT ts, dur, freq AS freq_1 FROM wattson_sp_freq WHERE cpu = 1;

-- Frequency and frequency transition information of CPU2
DROP VIEW IF EXISTS wattson_freq_2;
CREATE PERFETTO VIEW wattson_freq_2
AS
SELECT ts, dur, freq AS freq_2 FROM wattson_sp_freq WHERE cpu = 2;

-- Frequency and frequency transition information of CPU3
DROP VIEW IF EXISTS wattson_freq_3;
CREATE PERFETTO VIEW wattson_freq_3
AS
SELECT ts, dur, freq AS freq_3 FROM wattson_sp_freq WHERE cpu = 3;

-- Frequency and frequency transition information of CPU4
DROP VIEW IF EXISTS wattson_freq_4;
CREATE PERFETTO VIEW wattson_freq_4
AS
SELECT ts, dur, freq AS freq_4 FROM wattson_sp_freq WHERE cpu = 4;

-- Frequency and frequency transition information of CPU5
DROP VIEW IF EXISTS wattson_freq_5;
CREATE PERFETTO VIEW wattson_freq_5
AS
SELECT ts, dur, freq AS freq_5 FROM wattson_sp_freq WHERE cpu = 5;

-- Frequency and frequency transition information of CPU6
DROP VIEW IF EXISTS wattson_freq_6;
CREATE PERFETTO VIEW wattson_freq_6
AS
SELECT ts, dur, freq AS freq_6 FROM wattson_sp_freq WHERE cpu = 6;

-- Frequency and frequency transition information of CPU7
DROP VIEW IF EXISTS wattson_freq_7;
CREATE PERFETTO VIEW wattson_freq_7
AS
SELECT ts, dur, freq AS freq_7 FROM wattson_sp_freq WHERE cpu = 7;

-- Combine idle table n with tables that already have 0..n-1 idle.
DROP TABLE IF EXISTS wattson_idle_01;
CREATE VIRTUAL TABLE wattson_idle_01
USING
  SPAN_OUTER_JOIN(wattson_idle_0, wattson_idle_1);

DROP TABLE IF EXISTS wattson_idle_012;
CREATE VIRTUAL TABLE wattson_idle_012
USING
  SPAN_OUTER_JOIN(wattson_idle_01, wattson_idle_2);

DROP TABLE IF EXISTS wattson_idle_0123;
CREATE VIRTUAL TABLE wattson_idle_0123
USING
  SPAN_OUTER_JOIN(wattson_idle_012, wattson_idle_3);

DROP TABLE IF EXISTS wattson_idle_01234;
CREATE VIRTUAL TABLE wattson_idle_01234
USING
  SPAN_OUTER_JOIN(wattson_idle_0123, wattson_idle_4);

DROP TABLE IF EXISTS wattson_idle_012345;
CREATE VIRTUAL TABLE wattson_idle_012345
USING
  SPAN_OUTER_JOIN(wattson_idle_01234, wattson_idle_5);

DROP TABLE IF EXISTS wattson_idle_0123456;
CREATE VIRTUAL TABLE wattson_idle_0123456
USING
  SPAN_OUTER_JOIN(wattson_idle_012345, wattson_idle_6);

DROP TABLE IF EXISTS wattson_idle_01234567;
CREATE VIRTUAL TABLE wattson_idle_01234567
USING
  SPAN_OUTER_JOIN(wattson_idle_0123456, wattson_idle_7);

-- Combine freq table n with tables that already have 0..n-1 freqs.
DROP TABLE IF EXISTS wattson_freq_01;
CREATE VIRTUAL TABLE wattson_freq_01
USING
  SPAN_OUTER_JOIN(wattson_freq_0, wattson_freq_1);

DROP TABLE IF EXISTS wattson_freq_012;
CREATE VIRTUAL TABLE wattson_freq_012
USING
  SPAN_OUTER_JOIN(wattson_freq_01, wattson_freq_2);

DROP TABLE IF EXISTS wattson_freq_0123;
CREATE VIRTUAL TABLE wattson_freq_0123
USING
  SPAN_OUTER_JOIN(wattson_freq_012, wattson_freq_3);

DROP TABLE IF EXISTS wattson_freq_01234;
CREATE VIRTUAL TABLE wattson_freq_01234
USING
  SPAN_OUTER_JOIN(wattson_freq_0123, wattson_freq_4);

DROP TABLE IF EXISTS wattson_freq_012345;
CREATE VIRTUAL TABLE wattson_freq_012345
USING
  SPAN_OUTER_JOIN(wattson_freq_01234, wattson_freq_5);

DROP TABLE IF EXISTS wattson_freq_0123456;
CREATE VIRTUAL TABLE wattson_freq_0123456
USING
  SPAN_OUTER_JOIN(wattson_freq_012345, wattson_freq_6);

DROP TABLE IF EXISTS wattson_freq_01234567;
CREATE VIRTUAL TABLE wattson_freq_01234567
USING
  SPAN_OUTER_JOIN(wattson_freq_0123456, wattson_freq_7);

-- Combines idle and freq tables with all CPUs in the system to create unique system states in time.
DROP TABLE IF EXISTS wattson_idle_and_freq;
CREATE VIRTUAL TABLE wattson_idle_and_freq
USING
  SPAN_JOIN(wattson_freq_01234567, wattson_idle_01234567);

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

-- Convert the DDR count to rate so span_join won't overestimate.
DROP VIEW IF EXISTS wattson_ddr_rate;
CREATE PERFETTO VIEW wattson_ddr_rate
AS
SELECT
  -- Timestamp of a DDR section.
  ts,
  -- Duration of a DDR section.
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  -- Rate of DDR accesses in a section (i.e. count / dur).
  value / (lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts) AS ddr_rate_ghz
FROM counter AS c
INNER JOIN counter_track AS t
  ON c.track_id = t.id
WHERE t.name = "arm_dsu_0/bus_access/_cpu0";

-- Convert the L3 count to rate so span_join won't overestimate.
DROP VIEW IF EXISTS wattson_l3_rate;
CREATE PERFETTO VIEW wattson_l3_rate
AS
SELECT
  -- Timestamp of a L3 section.
  ts,
  -- Duration of a L3 section.
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  -- Rate of DDR accesses in a section (i.e. count / dur).
  value / (lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts) AS l3_rate_ghz
FROM counter AS c
INNER JOIN counter_track AS t
  ON c.track_id = t.id
WHERE t.name = "arm_dsu_0/l3d_cache/_cpu0";

-- Add extra column indicating that idle and frequency info are present before SPAN_JOIN with
-- the DSU PMU counters.
DROP VIEW IF EXISTS wattson_idle_freq;
CREATE PERFETTO VIEW wattson_idle_freq
AS
SELECT *, TRUE AS has_idle_freq
FROM wattson_idle_freq_suspend;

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
      round(dur * ddr_rate_ghz, 0) AS ddr_count,
      -- Number of L3 counts in this system state.
      round(dur * l3_rate_ghz, 0) AS l3_count
    FROM wattson_idle_freq_ddr_l3
    WHERE has_idle_freq IS NOT NULL
  )
SELECT
  -- Duration spent in this system state.
  sum(dur) AS duration,
  -- Number of l3 accesses in this system state.
  CAST(SUM(l3_count) as integer) AS l3_count,
  -- Number of DDR accesses in this system state.
  CAST(SUM(ddr_count) as integer) AS ddr_count,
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
GROUP BY
  freq_0, idle_0, freq_1, idle_1, freq_2, idle_2, freq_3, idle_3, freq_4, idle_4, freq_5, idle_5,
  freq_6, idle_6, freq_7, idle_7, suspended
ORDER BY duration DESC;
