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
-- device is active and consumes power for longer than the logs actually report.
CREATE PERFETTO FUNCTION _adjust_deep_idle(cpu_match INT, offset_ns INT)
RETURNS TABLE(idle INT, ts LONG, dur LONG) AS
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
              WHEN ts_next - ts > $offset_ns
                THEN ts + $offset_ns
              ELSE ts_next
              END
        ELSE ts
        END ts,
      ts_next,
      idle
    FROM wattson_idle_states
    WHERE cpu = $cpu_match
  )
SELECT
  -- Idle state of CPU.
  idle,
  -- Timestamp of when the current idle state transitioned.
  ts,
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU0
CREATE PERFETTO VIEW wattson_idle_0(
  -- Idle state of CPU0.
  idle_0 INT,
  -- Timestamp of when the current idle state transitioned.
  ts LONG,
  -- Duration of the current idle state.
  dur LONG
)
AS
SELECT
  -- Idle state of CPU0.
  idle as idle_0,
  -- Timestamp of when the CPU0 idle state transitioned.
  ts,
  -- Duration of CPU0 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(0, CPU0_deep_idle_offset_ns);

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
SELECT
  -- Idle state of CPU1.
  idle as idle_1,
  -- Timestamp of when the CPU1 idle state transitioned.
  ts,
  -- Duration of CPU1 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(1, CPU1_deep_idle_offset_ns);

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
SELECT
  -- Idle state of CPU2.
  idle as idle_2,
  -- Timestamp of when the CPU2 idle state transitioned.
  ts,
  -- Duration of CPU2 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(2, CPU2_deep_idle_offset_ns);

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
SELECT
  -- Idle state of CPU3.
  idle as idle_3,
  -- Timestamp of when the CPU3 idle state transitioned.
  ts,
  -- Duration of CPU3 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(3, CPU3_deep_idle_offset_ns);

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
SELECT
  -- Idle state of CPU4.
  idle as idle_4,
  -- Timestamp of when the CPU4 idle state transitioned.
  ts,
  -- Duration of CPU4 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(4, CPU4_deep_idle_offset_ns);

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
SELECT
  -- Idle state of CPU5.
  idle as idle_5,
  -- Timestamp of when the CPU5 idle state transitioned.
  ts,
  -- Duration of CPU5 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(5, CPU5_deep_idle_offset_ns);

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
SELECT
  -- Idle state of CPU6.
  idle as idle_6,
  -- Timestamp of when the CPU6 idle state transitioned.
  ts,
  -- Duration of CPU6 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(6, CPU6_deep_idle_offset_ns);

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
SELECT
  -- Idle state of CPU7.
  idle as idle_7,
  -- Timestamp of when the CPU7 idle state transitioned.
  ts,
  -- Duration of CPU7 current idle state.
  dur
FROM wattson_device_specific_values, _adjust_deep_idle(7, CPU7_deep_idle_offset_ns);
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

-- Simple copy of table with all CPU idle states so there is less replacement as new CPUs are added
CREATE PERFETTO TABLE wattson_idle_all(
  -- Timestamp of the current CPUs' state.
  ts LONG,
  -- Duration in nanoseconds of the current CPUs' state.
  dur INT,
  -- Idle state of CPU0.
  idle_0 INT,
  -- Idle state of CPU1.
  idle_1 INT,
  -- Idle state of CPU2.
  idle_2 INT,
  -- Idle state of CPU3.
  idle_3 INT,
  -- Idle state of CPU4.
  idle_4 INT,
  -- Idle state of CPU5.
  idle_5 INT,
  -- Idle state of CPU6.
  idle_6 INT,
  -- Idle state of CPU7.
  idle_7 INT
)
AS
SELECT
  *
FROM wattson_idle_01234567;

