--
-- Copyright 2022 The Android Open Source Project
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

INCLUDE PERFETTO MODULE time.conversion;
INCLUDE PERFETTO MODULE intervals.overlap;

CREATE PERFETTO FUNCTION is_spans_overlapping(
  ts1 LONG,
  ts_end1 LONG,
  ts2 LONG,
  ts_end2 LONG)
RETURNS BOOL AS
SELECT intervals_are_overlapping($ts1, $ts_end1, $ts2, $ts_end2);

CREATE PERFETTO FUNCTION spans_overlapping_dur(
  ts1 LONG,
  dur1 LONG,
  ts2 LONG,
  dur2 LONG
)
RETURNS INT AS
SELECT intervals_overlapping_dur($ts1, $dur1, $ts2, $dur2);

CREATE PERFETTO FUNCTION ns(nanos INT)
RETURNS INT AS
SELECT time_ns($nanos);

CREATE PERFETTO FUNCTION us(micros INT)
RETURNS INT AS
SELECT time_us($micros);

CREATE PERFETTO FUNCTION ms(millis INT)
RETURNS INT AS
SELECT time_ms($millis);

CREATE PERFETTO FUNCTION seconds(seconds INT)
RETURNS INT AS
SELECT time_seconds($seconds);

CREATE PERFETTO FUNCTION minutes(minutes INT)
RETURNS INT AS
SELECT time_minutes($minutes);

CREATE PERFETTO FUNCTION hours(hours INT)
RETURNS INT AS
SELECT time_hours($hours);

CREATE PERFETTO FUNCTION days(days INT)
RETURNS INT AS
SELECT time_days($days);
