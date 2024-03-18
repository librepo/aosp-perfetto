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
CREATE OR REPLACE PERFETTO FUNCTION _adjust_deep_idle(cpu_match INT, offset_ns INT)
RETURNS TABLE(idle INT, ts LONG, dur LONG) AS
WITH
  -- Attempt to modify idle duration if applicable.
  idle_mod AS (
    SELECT
      -- Adjusted ts if applicable, which makes the current deep idle state slightly shorter.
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
      -- Timestamp of the nominal next idle state transition.
      ts_next,
      -- Current idle state.
      idle
    FROM wattson_idle_states
    WHERE cpu = $cpu_match
  )
SELECT
  -- Idle state of CPU.
  idle,
  -- Timestamp of when the current idle state transitioned.
  ts,
  -- Duration of the current idle state.
  lead(ts) OVER (ORDER by ts) - ts as dur
FROM idle_mod
WHERE ts != ts_next;

-- adjust deep idle offset for CPU0
DROP VIEW IF EXISTS wattson_idle_0;
CREATE PERFETTO VIEW wattson_idle_0
AS
SELECT
  -- Idle state of CPU0.
  idle as idle_0,
  -- Timestamp of when the CPU0 idle state transitioned.
  ts,
  -- Duration of CPU0 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(0, v.CPU0_deep_idle_offset_ns);

-- adjust deep idle offset for CPU1
DROP VIEW IF EXISTS wattson_idle_1;
CREATE PERFETTO VIEW wattson_idle_1
AS
SELECT
  -- Idle state of CPU1.
  idle as idle_1,
  -- Timestamp of when the CPU1 idle state transitioned.
  ts,
  -- Duration of CPU1 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(1, v.CPU1_deep_idle_offset_ns);

-- adjust deep idle offset for CPU2
DROP VIEW IF EXISTS wattson_idle_2;
CREATE PERFETTO VIEW wattson_idle_2
AS
SELECT
  -- Idle state of CPU2.
  idle as idle_2,
  -- Timestamp of when the CPU2 idle state transitioned.
  ts,
  -- Duration of CPU2 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(2, v.CPU2_deep_idle_offset_ns);

-- adjust deep idle offset for CPU3
DROP VIEW IF EXISTS wattson_idle_3;
CREATE PERFETTO VIEW wattson_idle_3
AS
SELECT
  -- Idle state of CPU3.
  idle as idle_3,
  -- Timestamp of when the CPU3 idle state transitioned.
  ts,
  -- Duration of CPU3 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(3, v.CPU3_deep_idle_offset_ns);

-- adjust deep idle offset for CPU4
DROP VIEW IF EXISTS wattson_idle_4;
CREATE PERFETTO VIEW wattson_idle_4
AS
SELECT
  -- Idle state of CPU4.
  idle as idle_4,
  -- Timestamp of when the CPU4 idle state transitioned.
  ts,
  -- Duration of CPU4 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(4, v.CPU4_deep_idle_offset_ns);

-- adjust deep idle offset for CPU5
DROP VIEW IF EXISTS wattson_idle_5;
CREATE PERFETTO VIEW wattson_idle_5
AS
SELECT
  -- Idle state of CPU5.
  idle as idle_5,
  -- Timestamp of when the CPU5 idle state transitioned.
  ts,
  -- Duration of CPU5 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(5, v.CPU5_deep_idle_offset_ns);

-- adjust deep idle offset for CPU6
DROP VIEW IF EXISTS wattson_idle_6;
CREATE PERFETTO VIEW wattson_idle_6
AS
SELECT
  -- Idle state of CPU6.
  idle as idle_6,
  -- Timestamp of when the CPU6 idle state transitioned.
  ts,
  -- Duration of CPU6 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(6, v.CPU6_deep_idle_offset_ns);

-- adjust deep idle offset for CPU7
DROP VIEW IF EXISTS wattson_idle_7;
CREATE PERFETTO VIEW wattson_idle_7
AS
SELECT
  -- Idle state of CPU7.
  idle as idle_7,
  -- Timestamp of when the CPU7 idle state transitioned.
  ts,
  -- Duration of CPU7 current idle state.
  dur
FROM wattson_device_specific_values v, _adjust_deep_idle(7, v.CPU7_deep_idle_offset_ns);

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

-- Simple copy of table with all CPU idle states so there is less replacement as new CPUs are added
CREATE OR REPLACE PERFETTO TABLE wattson_idle_all
AS
SELECT
  *
FROM wattson_idle_01234567;

