--
-- Copyright 2023 The Android Open Source Project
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

INCLUDE PERFETTO MODULE common.timestamps;

-- Timestamp of first counter value in a counter.
--
-- @arg counter_track_id  INT Id of a counter track with a counter.
-- @ret LONG                  Timestamp of first counter value. Null if doesn't exist.
CREATE PERFETTO FUNCTION earliest_timestamp_for_counter_track(counter_track_id INT)
RETURNS LONG AS
SELECT MIN(ts) FROM counter WHERE counter.track_id = $counter_track_id;

-- Counter values with details of counter track with calculated duration of each counter value.
-- Duration is calculated as time from counter to the next counter.
--
-- @arg counter_track_id INT   Id of track counter track.
-- @column ts                  Timestamp of the counter value.
-- @column dur                 Duration of the counter value.
-- @column value               Counter value.
-- @column track_id            If of the counter track.
-- @column track_name          Name of the counter track.
-- @column track_arg_set_id    Counter track set id.
-- @column arg_set_id          Counter arg set id.
CREATE PERFETTO FUNCTION counter_with_dur_for_track(counter_track_id INT)
RETURNS TABLE(
    ts LONG,
    dur LONG,
    value DOUBLE,
    track_id INT,
    track_name STRING,
    track_arg_set_id INT,
    arg_set_id INT
) AS
SELECT
  ts,
  LEAD(ts, 1, trace_end()) OVER(ORDER BY ts) - ts AS dur,
  value,
  track.id AS track_id,
  track.name AS track_name,
  track.source_arg_set_id AS track_arg_set_id,
  counter.arg_set_id AS arg_set_id
FROM counter
JOIN counter_track track ON track.id = counter.track_id
WHERE track.id = $counter_track_id;

-- COUNTER_WITH_DUR_FOR_TRACK but in a specified time.
-- Does calculation over the table ends - creates an artificial counter value at
-- the start if needed and chops the duration of the last timestamps in range.
--
-- @arg counter_track_id INT   Id of track counter track.
-- @arg start_ts LONG          Timestamp of the timerange start.
-- Can be earlier than the first counter value.
-- @arg end_ts LONG            Timestamp of the timerange end.
-- @column ts                  Timestamp of the counter value.
-- @column dur                 Duration of the counter value.
-- @column value               Counter value.
-- @column track_id            If of the counter track.
-- @column track_name          Name of the counter track.
-- @column track_arg_set_id    Counter track set id.
-- @column arg_set_id          Counter arg set id.
CREATE PERFETTO FUNCTION COUNTER_FOR_TIME_RANGE(
  counter_track_id INT, start_ts LONG, end_ts LONG)
RETURNS TABLE(
  ts LONG,
  dur LONG,
  value DOUBLE,
  track_id INT,
  track_name STRING,
  track_arg_set_id INT,
  arg_set_id INT
) AS
SELECT
  IIF(ts < $start_ts, $start_ts, ts) AS ts,
  IIF(
    ts < $start_ts,
    dur - ($start_ts - ts),
    IIF(ts + dur > $end_ts, $end_ts - ts, dur)) AS dur,
  value,
  track_id,
  track_name,
  track_arg_set_id,
  arg_set_id
FROM counter_with_dur_for_track($counter_track_id)
WHERE TRUE
  AND ts + dur >= $start_ts
  AND ts < $end_ts
ORDER BY ts ASC;


-- Rolling average of a counter for a given window size.
-- The return value is trailing, i.e. the value at T corresponds to the average
-- original counter value for the window [T - window_size, T).
-- Important: this macro assumes that the provided counter table is const-valued
-- (i.e. the counter value is constant between two consecutive timestamps) and
-- returns a counter table which is also linear-valued (i.e. the counter value
-- is linear between two consecutive timestamps).
CREATE PERFETTO MACRO counter_window_average(
  tbl TableOrSubquery,
  ts_column Expr,
  value_column Expr,
  window_size Expr
) RETURNS TableOrSubquery AS
(
-- Algorithm:
-- For each segment, independently compute its contribution to the rolling average.
-- To simplify computations, we compute them as "rate", i.e. value change over time.
-- Each segment [T1, T2) has two different (potentially overlapping) contribution phases:
-- 1. [T1, T1 + window_size): the segment starts contributing to the rolling average.
-- 1a (T1): the contribution starts, and the rolling average increases with rate = value/window_size.
-- 1b (T1 + window_size): the contribution ends, and the rate becomes 0, changing by -value/window_size.
-- 2. [T2, T2 + window_size): the segment stops contributing to the rolling average.
-- 2a (T2): the contribution starts to end, so the rolling average starts to decrease with rate = -value/window_size.
-- 2b (T2 + window_size): the decrease ends, so the rate becomes 0, changing by +value/window_size.
WITH
_data AS (
  SELECT
    $ts_column as ts,
    LEAD($ts_column) OVER (ORDER BY $ts_column) - $ts_column AS dur,
    CAST($value_column AS FLOAT) as value
  FROM $tbl
),
_point_1a AS (
  SELECT
    ts,
    value / $window_size as rate
  FROM _data
),
_point_1b AS (
  SELECT
    ts + $window_size as ts,
    - value / $window_size as rate
  FROM _data
),
_point_2a AS (
  SELECT
    ts + dur as ts,
    - value / $window_size as rate
  FROM _data
  WHERE dur >= 0
),
_point_2b AS (
  SELECT
    ts + dur + $window_size as ts,
    value / $window_size as rate
  FROM _data
  WHERE dur >= 0
),
_events AS (
  SELECT * FROM _point_1a
  UNION ALL
  SELECT * FROM _point_1b
  UNION ALL
  SELECT * FROM _point_2a
  UNION ALL
  SELECT * FROM _point_2b
),
-- Merge events with the same timestamp to avoid artifacs in the resulting data.
_merged_events AS (
  SELECT ts, sum(rate) as rate
  FROM _events
  GROUP BY ts
),
-- Compute the effective rate at each timestamp by computing cumulative sum.
_timeline AS (
  SELECT
    ts,
    lead(ts) over (order by ts) - ts as dur,
    sum(rate) over (order by ts) as effective_rate
  FROM _merged_events
),
-- Compute the deltas (rate * duration) for each segment and add them up
-- to add the resulting values. Note that rate on a given segment contributes
-- to the value at the end of the segment (next_value).
_timeline2 AS (
  SELECT
    ts,
    sum(effective_rate * dur) over (order by ts) as next_value
  FROM _timeline
),
-- Shift the values by 1 to get the value at the beginning of the segment.
_timeline3 AS (
  SELECT
    ts,
    ifnull(lag(next_value) OVER (ORDER BY ts), 0.0) as value
  FROM _timeline2
)
SELECT ts, value
FROM _timeline3
);