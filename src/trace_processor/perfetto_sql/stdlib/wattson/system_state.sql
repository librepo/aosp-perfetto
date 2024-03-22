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

-- Device_specific_values that will be changed based on the device.
CREATE PERFETTO VIEW wattson_device_specific_values(
  -- Deep idle time offset adjustment for CPU0.
  CPU0_deep_idle_offset_ns INT,
  -- Deep idle time offset adjustment for CPU1.
  CPU1_deep_idle_offset_ns INT,
  -- Deep idle time offset adjustment for CPU2.
  CPU2_deep_idle_offset_ns INT,
  -- Deep idle time offset adjustment for CPU3.
  CPU3_deep_idle_offset_ns INT,
  -- Deep idle time offset adjustment for CPU4.
  CPU4_deep_idle_offset_ns INT,
  -- Deep idle time offset adjustment for CPU5.
  CPU5_deep_idle_offset_ns INT,
  -- Deep idle time offset adjustment for CPU6.
  CPU6_deep_idle_offset_ns INT,
  -- Deep idle time offset adjustment for CPU7.
  CPU7_deep_idle_offset_ns INT
)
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
CREATE PERFETTO VIEW wattson_sp_freq(
  -- Timestamp of the frequency change.
  ts LONG,
  -- Duration of the current frequency before the next frequency change.
  dur LONG,
  -- The current CPU being described.
  cpu INT,
  -- Frequency in kHz.
  freq INT
)
AS
SELECT
  ts,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  cpu,
  CAST(value AS integer) AS freq
FROM counter
JOIN cpu_counter_track
  ON counter.track_id = cpu_counter_track.id
WHERE cpu_counter_track.name = 'cpufreq';

-- Gets all the cpu idle slices and info for determining deep idle time offset.
CREATE PERFETTO VIEW wattson_idle_states(
  -- Timestamp of the current idle state transition.
  ts LONG,
  -- Duration of the current idle state before the next idle state transistion.
  dur LONG,
  -- Timestamp of the next idle state change.
  ts_next LONG,
  -- CPU that corresponds to the current idle state.
  cpu INT,
  -- Previous idle state before the current idle state.
  idle_prev INT,
  -- Current idle state.
  idle INT
)
AS
SELECT
  ts,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) AS ts_next,
  cpu,
  lag(CAST(CASE WHEN value = 4294967295 THEN -1 ELSE value END AS integer))
    OVER (PARTITION BY track_id ORDER BY ts) AS idle_prev,
  CAST(CASE WHEN value = 4294967295 THEN -1 ELSE value END AS integer) AS idle
FROM counter
JOIN cpu_counter_track
  ON counter.track_id = cpu_counter_track.id
WHERE cpu_counter_track.name = 'cpuidle';

-- Adjust duration of active portion to be slightly longer to account for
-- overhead cost of transitioning out of deep idle. This is done because the
-- device is active and consuming power for longer then the logs actually
-- report.
-- Adjust deep idle offset for CPU0.
CREATE PERFETTO VIEW wattson_idle_0(
  -- Idle state of CPU0.
  idle_0 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 0
  )
SELECT
  idle AS idle_0,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU1
CREATE PERFETTO VIEW wattson_idle_1(
  -- Idle state of CPU1.
  idle_1 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 1
  )
SELECT
  idle AS idle_1,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU2
CREATE PERFETTO VIEW wattson_idle_2(
  -- Idle state of CPU2.
  idle_2 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 2
  )
SELECT
  idle AS idle_2,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU3
CREATE PERFETTO VIEW wattson_idle_3(
  -- Idle state of CPU3.
  idle_3 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 3
  )
SELECT
  idle AS idle_3,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU4
CREATE PERFETTO VIEW wattson_idle_4(
  -- Idle state of CPU4.
  idle_4 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 4
  )
SELECT
  idle AS idle_4,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU5
CREATE PERFETTO VIEW wattson_idle_5(
  -- Idle state of CPU5.
  idle_5 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 5
  )
SELECT
  idle AS idle_5,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU6
CREATE PERFETTO VIEW wattson_idle_6(
  -- Idle state of CPU6.
  idle_6 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 6
  )
SELECT
  idle AS idle_6,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU7
CREATE PERFETTO VIEW wattson_idle_7(
  -- Idle state of CPU7.
  idle_7 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state
      -- slightly shorter.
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
      ts_next,
      idle
    FROM wattson_idle_states
    CROSS JOIN wattson_device_specific_values
    WHERE cpu = 7
  )
SELECT
  idle AS idle_7,
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- Frequency and frequency transition information of CPU0
CREATE PERFETTO VIEW wattson_freq_0(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_0 INT
)
AS
SELECT ts, dur, freq AS freq_0 FROM wattson_sp_freq WHERE cpu = 0;

-- Frequency and frequency transition information of CPU1
CREATE PERFETTO VIEW wattson_freq_1(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_1 INT
)
AS
SELECT ts, dur, freq AS freq_1 FROM wattson_sp_freq WHERE cpu = 1;

-- Frequency and frequency transition information of CPU2
CREATE PERFETTO VIEW wattson_freq_2(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_2 INT
)
AS
SELECT ts, dur, freq AS freq_2 FROM wattson_sp_freq WHERE cpu = 2;

-- Frequency and frequency transition information of CPU3
CREATE PERFETTO VIEW wattson_freq_3(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_3 INT
)
AS
SELECT ts, dur, freq AS freq_3 FROM wattson_sp_freq WHERE cpu = 3;

-- Frequency and frequency transition information of CPU4
CREATE PERFETTO VIEW wattson_freq_4(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_4 INT
)
AS
SELECT ts, dur, freq AS freq_4 FROM wattson_sp_freq WHERE cpu = 4;

-- Frequency and frequency transition information of CPU5
CREATE PERFETTO VIEW wattson_freq_5(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_5 INT
)
AS
SELECT ts, dur, freq AS freq_5 FROM wattson_sp_freq WHERE cpu = 5;

-- Frequency and frequency transition information of CPU6
CREATE PERFETTO VIEW wattson_freq_6(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_6 INT
)
AS
SELECT ts, dur, freq AS freq_6 FROM wattson_sp_freq WHERE cpu = 6;

-- Frequency and frequency transition information of CPU7
CREATE PERFETTO VIEW wattson_freq_7(
  -- Timestamp of frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency of this CPU slice.
  freq_7 INT
)
AS
SELECT ts, dur, freq AS freq_7 FROM wattson_sp_freq WHERE cpu = 7;

-- Combine idle tables to form with info for idle of CPU01.
CREATE VIRTUAL TABLE wattson_idle_01
USING
  SPAN_OUTER_JOIN(wattson_idle_0, wattson_idle_1);

-- Combine idle tables to form with info for idle of CPU012.
CREATE VIRTUAL TABLE wattson_idle_012
USING
  SPAN_OUTER_JOIN(wattson_idle_01, wattson_idle_2);

-- Combine idle tables to form with info for idle of CPU0123.
CREATE VIRTUAL TABLE wattson_idle_0123
USING
  SPAN_OUTER_JOIN(wattson_idle_012, wattson_idle_3);

-- Combine idle tables to form with info for idle of CPU01234.
CREATE VIRTUAL TABLE wattson_idle_01234
USING
  SPAN_OUTER_JOIN(wattson_idle_0123, wattson_idle_4);

-- Combine idle tables to form with info for idle of CPU012345.
CREATE VIRTUAL TABLE wattson_idle_012345
USING
  SPAN_OUTER_JOIN(wattson_idle_01234, wattson_idle_5);

-- Combine idle tables to form with info for idle of CPU0123456.
CREATE VIRTUAL TABLE wattson_idle_0123456
USING
  SPAN_OUTER_JOIN(wattson_idle_012345, wattson_idle_6);

-- Combine idle tables to form with info for idle of CPU01234567.
CREATE VIRTUAL TABLE wattson_idle_01234567
USING
  SPAN_OUTER_JOIN(wattson_idle_0123456, wattson_idle_7);

-- Combine frequency tables to form with info for idle of CPU01.
CREATE VIRTUAL TABLE wattson_freq_01
USING
  SPAN_OUTER_JOIN(wattson_freq_0, wattson_freq_1);

-- Combine frequency tables to form with info for idle of CPU012.
CREATE VIRTUAL TABLE wattson_freq_012
USING
  SPAN_OUTER_JOIN(wattson_freq_01, wattson_freq_2);

-- Combine frequency tables to form with info for idle of CPU0123.
CREATE VIRTUAL TABLE wattson_freq_0123
USING
  SPAN_OUTER_JOIN(wattson_freq_012, wattson_freq_3);

-- Combine frequency tables to form with info for idle of CPU01234.
CREATE VIRTUAL TABLE wattson_freq_01234
USING
  SPAN_OUTER_JOIN(wattson_freq_0123, wattson_freq_4);

-- Combine frequency tables to form with info for idle of CPU012345.
CREATE VIRTUAL TABLE wattson_freq_012345
USING
  SPAN_OUTER_JOIN(wattson_freq_01234, wattson_freq_5);

-- Combine frequency tables to form with info for idle of CPU0123456.
CREATE VIRTUAL TABLE wattson_freq_0123456
USING
  SPAN_OUTER_JOIN(wattson_freq_012345, wattson_freq_6);

-- Combine frequency tables to form with info for idle of CPU01234567.
CREATE VIRTUAL TABLE wattson_freq_01234567
USING
  SPAN_OUTER_JOIN(wattson_freq_0123456, wattson_freq_7);

-- Combines idle and freq tables of all CPUs to create system state.
CREATE VIRTUAL TABLE wattson_idle_and_freq
USING
  SPAN_JOIN(wattson_freq_01234567, wattson_idle_01234567);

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

-- Convert the DDR count to rate so span_join won't overestimate.
CREATE PERFETTO VIEW wattson_ddr_rate(
  -- Timestamp of a DDR section.
  ts LONG,
  -- Duration of a DDR section.
  dur LONG,
  -- Rate of DDR accesses in a section (i.e. count / dur).
  ddr_rate_ghz INT
)
AS
SELECT
  ts,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  value / (lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts) AS ddr_rate_ghz
FROM counter AS c
INNER JOIN counter_track AS t
  ON c.track_id = t.id
WHERE t.name = "arm_dsu_0/bus_access/_cpu0";

-- Convert the L3 count to rate so span_join won't overestimate.
CREATE PERFETTO VIEW wattson_l3_rate(
  -- Timestamp of a L3 section.
  ts LONG,
  -- Duration of a L3 section.
  dur LONG,
  -- Rate of L3 accesses in a section (i.e. count / dur).
  l3_rate_ghz INT
)
AS
SELECT
  ts,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  value / (lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts) AS l3_rate_ghz
FROM counter AS c
INNER JOIN counter_track AS t
  ON c.track_id = t.id
WHERE t.name = "arm_dsu_0/l3d_cache/_cpu0";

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
      round(dur * ddr_rate_ghz, 0) AS ddr_count,
      -- Number of L3 counts in this system state.
      round(dur * l3_rate_ghz, 0) AS l3_count
    FROM wattson_idle_freq_ddr_l3
    WHERE has_idle_freq IS NOT NULL
  )
SELECT
  sum(dur) AS duration,
  CAST(SUM(l3_count) as integer) AS l3_count,
  CAST(SUM(ddr_count) as integer) AS ddr_count,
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
GROUP BY
  freq_0, idle_0, freq_1, idle_1, freq_2, idle_2, freq_3, idle_3, freq_4,
  idle_4, freq_5, idle_5, freq_6, idle_6, freq_7, idle_7, suspended
ORDER BY duration DESC;
