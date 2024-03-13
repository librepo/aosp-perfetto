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
-- Gets all the cpu frequency slices.

INCLUDE PERFETTO MODULE counters.intervals;

-- Slice information such as start time and duration of every frequency change
-- for each CPU.
CREATE PERFETTO TABLE _freq_slices(
  -- Timestamp of the frequency change.
  ts LONG,
  -- Duration of the frequency before the next frequency change.
  dur LONG,
  -- The CPU being described.
  cpu INT,
  -- Frequency in kHz.
  freq INT
)
AS
SELECT ts, dur, cpu, cast_int!(value) as freq
FROM
counter_leading_intervals!((
  SELECT counter.*
  FROM counter
  JOIN cpu_counter_track track
  ON track.id = counter.track_id AND track.name = 'cpufreq'
))
JOIN cpu_counter_track track
ON track_id = track.id;

-- Filters for CPU specific frequency slices
CREATE PERFETTO FUNCTION _cpu_freq_slice(cpu_match INT)
RETURNS TABLE(
  -- Timestamp of the frequency transition.
  ts LONG,
  -- Duration of this frequency slice.
  dur LONG,
  -- Frequency in kHz of this CPU slice.
  freq INT)
AS
SELECT ts, dur, freq
FROM _freq_slices WHERE cpu = $cpu_match;

-- _freq_slices_cpux has CPUx specific frequency slices.
CREATE PERFETTO TABLE _freq_slices_cpu0
AS
SELECT ts, dur, freq AS freq_0 FROM _cpu_freq_slice(0);

CREATE PERFETTO TABLE _freq_slices_cpu1
AS
SELECT ts, dur, freq AS freq_1 FROM _cpu_freq_slice(1);

CREATE PERFETTO TABLE _freq_slices_cpu2
AS
SELECT ts, dur, freq AS freq_2 FROM _cpu_freq_slice(2);

CREATE PERFETTO TABLE _freq_slices_cpu3
AS
SELECT ts, dur, freq AS freq_3 FROM _cpu_freq_slice(3);

CREATE PERFETTO TABLE _freq_slices_cpu4
AS
SELECT ts, dur, freq AS freq_4 FROM _cpu_freq_slice(4);

CREATE PERFETTO TABLE _freq_slices_cpu5
AS
SELECT ts, dur, freq AS freq_5 FROM _cpu_freq_slice(5);

CREATE PERFETTO TABLE _freq_slices_cpu6
AS
SELECT ts, dur, freq AS freq_6 FROM _cpu_freq_slice(6);

CREATE PERFETTO TABLE _freq_slices_cpu7
AS
SELECT ts, dur, freq AS freq_7 FROM _cpu_freq_slice(7);

-- SPAN_OUTER_JOIN of all CPUs' frequency tables.
CREATE VIRTUAL TABLE _freq_slices_cpu01
USING
  SPAN_OUTER_JOIN(_freq_slices_cpu0, _freq_slices_cpu1);

CREATE VIRTUAL TABLE _freq_slices_cpu012
USING
  SPAN_OUTER_JOIN(_freq_slices_cpu01, _freq_slices_cpu2);

CREATE VIRTUAL TABLE _freq_slices_cpu0123
USING
  SPAN_OUTER_JOIN(_freq_slices_cpu012, _freq_slices_cpu3);

CREATE VIRTUAL TABLE _freq_slices_cpu01234
USING
  SPAN_OUTER_JOIN(_freq_slices_cpu0123, _freq_slices_cpu4);

CREATE VIRTUAL TABLE _freq_slices_cpu012345
USING
  SPAN_OUTER_JOIN(_freq_slices_cpu01234, _freq_slices_cpu5);

CREATE VIRTUAL TABLE _freq_slices_cpu0123456
USING
  SPAN_OUTER_JOIN(_freq_slices_cpu012345, _freq_slices_cpu6);

CREATE VIRTUAL TABLE _freq_slices_cpu01234567
USING
  SPAN_OUTER_JOIN(_freq_slices_cpu0123456, _freq_slices_cpu7);

-- Table that holds time slices of the trace with the frequency transition
-- information of every CPU in the system.
CREATE PERFETTO TABLE wattson_freq_all(
  -- Timestamp of the current CPUs' state.
  ts LONG,
  -- Duration in nanoseconds of the current CPUs' state.
  dur INT,
  -- Frequency of CPU0.
  freq_0 INT,
  -- Frequency of CPU1.
  freq_1 INT,
  -- Frequency of CPU2.
  freq_2 INT,
  -- Frequency of CPU3.
  freq_3 INT,
  -- Frequency of CPU4.
  freq_4 INT,
  -- Frequency of CPU5.
  freq_5 INT,
  -- Frequency of CPU6.
  freq_6 INT,
  -- Frequency of CPU7.
  freq_7 INT
)
AS
SELECT * FROM _freq_slices_cpu01234567
WHERE dur > 0;
