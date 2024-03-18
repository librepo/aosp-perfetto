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

-- Slice information such as start time and duration of every frequency change for each CPU.
CREATE PERFETTO VIEW wattson_sp_freq(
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
SELECT
  ts,
  dur,
  cpu,
  cast_int!(value) as freq
FROM
counter_leading_intervals!((
  SELECT counter.*
  FROM counter
  JOIN cpu_counter_track track
  ON track.id = counter.track_id AND track.name = 'cpufreq'
))
JOIN cpu_counter_track track
ON track_id = track.id;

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

-- Simple copy of table with all CPU frequencies so there is less replacement as new CPUs are added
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
SELECT
  *
FROM wattson_freq_01234567
WHERE dur > 0;
