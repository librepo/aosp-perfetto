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

-- Simple copy of table with all CPU frequencies so there is less replacement as new CPUs are added
CREATE OR REPLACE PERFETTO TABLE wattson_freq_all
AS
SELECT
  *
FROM wattson_freq_01234567;

