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

INCLUDE PERFETTO MODULE android.device_info;
INCLUDE PERFETTO MODULE counters.intervals;
INCLUDE PERFETTO MODULE wattson.device_offsets;

-- Get the corresponding deep idle time offset based on device and CPU.
CREATE PERFETTO FUNCTION _get_deep_idle_offset(cpu INT)
RETURNS INT
AS
SELECT offset_ns
FROM _wattson_cpu_deep_idle_offsets as offsets, android_device_info as device
WHERE
  offsets.device = device.name AND cpu = $cpu;

-- Gets all the cpu idle slices and info for determining deep idle time offset.
CREATE PERFETTO TABLE _idle_slices
AS
SELECT
   ts,
   dur,
   lead(ts, 1, trace_end()) OVER (PARTITION BY track_id ORDER BY ts) AS ts_next,
   cpu,
   lag(cast_int!(IIF(value = 4294967295, -1, value)))
     OVER (PARTITION BY track_id ORDER BY ts) AS idle_prev,
   cast_int!(IIF(value = 4294967295, -1, value)) AS idle
FROM
counter_leading_intervals!((
  SELECT counter.*
  FROM counter
  JOIN cpu_counter_track track
  ON track.id = counter.track_id and track.name = 'cpuidle'
))
JOIN cpu_counter_track track
ON track_id = track.id;

-- Adjust duration of active portion to be slightly longer to account for
-- overhead cost of transitioning out of deep idle. This is done because the
-- device is active and consumes power for longer than the logs actually report.
CREATE PERFETTO FUNCTION _adjust_deep_idle(cpu_match INT)
RETURNS TABLE(ts LONG, dur INT, idle INT) AS
WITH
  offset_ns AS (
    SELECT IFNULL(_get_deep_idle_offset($cpu_match), 0) as offset_ns
  ),
  -- Adjusted ts if applicable, which makes the current deep idle state
  -- slightly shorter.
  idle_mod AS (
    SELECT
      IIF(
        idle_prev = -1 AND idle = 1,
        IIF(
          ts_next - ts > offset_ns,
          ts + offset_ns,
          ts_next
        ),
        ts
      ) as ts,
      ts_next,
      idle
    FROM _idle_slices, offset_ns
    WHERE cpu = $cpu_match
  )
SELECT
  ts,
  lead(ts, 1, trace_end()) OVER (ORDER by ts) - ts as dur,
  idle
FROM idle_mod
WHERE ts != ts_next;

-- idle_slices_cpux has CPUx specific idle state slices.
CREATE PERFETTO TABLE _idle_slices_cpu0
AS
SELECT idle as idle_0, ts, dur
FROM _adjust_deep_idle(0);

CREATE PERFETTO TABLE _idle_slices_cpu1
AS
SELECT idle as idle_1, ts, dur
FROM _adjust_deep_idle(1);

CREATE PERFETTO TABLE _idle_slices_cpu2
AS
SELECT idle as idle_2, ts, dur
FROM _adjust_deep_idle(2);

CREATE PERFETTO TABLE _idle_slices_cpu3
AS
SELECT idle as idle_3, ts, dur
FROM _adjust_deep_idle(3);

CREATE PERFETTO TABLE _idle_slices_cpu4
AS
SELECT idle as idle_4, ts, dur
FROM _adjust_deep_idle(4);

CREATE PERFETTO TABLE _idle_slices_cpu5
AS
SELECT idle as idle_5, ts, dur
FROM _adjust_deep_idle(5);

CREATE PERFETTO TABLE _idle_slices_cpu6
AS
SELECT idle as idle_6, ts, dur
FROM _adjust_deep_idle(6);

CREATE PERFETTO TABLE _idle_slices_cpu7
AS
SELECT idle as idle_7, ts, dur
FROM _adjust_deep_idle(7);

-- SPAN_OUTER_JOIN of all CPUs' idle state tables.
CREATE VIRTUAL TABLE _idle_slices_cpu01
USING
  SPAN_OUTER_JOIN(_idle_slices_cpu0, _idle_slices_cpu1);

CREATE VIRTUAL TABLE _idle_slices_cpu012
USING
  SPAN_OUTER_JOIN(_idle_slices_cpu01, _idle_slices_cpu2);

CREATE VIRTUAL TABLE _idle_slices_cpu0123
USING
  SPAN_OUTER_JOIN(_idle_slices_cpu012, _idle_slices_cpu3);

CREATE VIRTUAL TABLE _idle_slices_cpu01234
USING
  SPAN_OUTER_JOIN(_idle_slices_cpu0123, _idle_slices_cpu4);

CREATE VIRTUAL TABLE _idle_slices_cpu012345
USING
  SPAN_OUTER_JOIN(_idle_slices_cpu01234, _idle_slices_cpu5);

CREATE VIRTUAL TABLE _idle_slices_cpu0123456
USING
  SPAN_OUTER_JOIN(_idle_slices_cpu012345, _idle_slices_cpu6);

CREATE VIRTUAL TABLE _idle_slices_cpu01234567
USING
  SPAN_OUTER_JOIN(_idle_slices_cpu0123456, _idle_slices_cpu7);

-- Table that holds time slices of the entire trace with the idle state
-- transition information of every CPU in the system.
CREATE PERFETTO TABLE wattson_idle_all(
  -- Timestamp of the current CPUs' state.
  ts LONG,
  -- Duration in nanoseconds of the current CPUs' idle state.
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
SELECT * FROM _idle_slices_cpu01234567
WHERE dur > 0;

