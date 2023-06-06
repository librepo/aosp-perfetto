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

SELECT RUN_METRIC('chrome/event_latency_scroll_jank_cause.sql');

-- Selects EventLatency slices that correspond with janks in a scroll.
--
-- @column id            The slice id.
-- @column ts            The start timestamp of the slice.
-- @column dur           The duration of the slice.
-- @column track_id      The track_id for the slice.
-- @column name          The name of the slice (EventLatency).
-- @column cause_of_jank The stage of EventLatency that the caused the jank.
-- @column sub_cause_of_jank    The stage of cause_of_jank that caused the jank.
CREATE TABLE chrome_janky_event_latencies AS
  SELECT
    s.id,
    s.ts,
    s.dur,
    s.track_id,
    s.name,
    e.cause_of_jank,
    e.sub_cause_of_jank
FROM slice s
JOIN event_latency_scroll_jank_cause e
  ON s.id = e.slice_id;

-- Defines slices for all of janky scrolling intervals in a trace.
--
-- @column id            The unique identifier of the janky interval.
-- @column ts            The start timestamp of the janky interval.
-- @column dur           The duration of the janky interval.
CREATE TABLE chrome_scroll_jank_intervals AS
-- Sub-table to retrieve all janky slice timestamps. Ordering calculations are
-- based on timestamps rather than durations.
WITH janky_latencies AS (
  SELECT
    s.ts AS start_ts,
    s.ts + s.dur AS end_ts
  FROM chrome_janky_event_latencies s),
-- Determine the local maximum timestamp for janks thus far; this will allow
-- us to coalesce all earlier events up to the maximum.
ordered_jank_end_ts AS (
  SELECT
    *,
    MAX(end_ts) OVER (
      ORDER BY start_ts ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW)
      AS max_end_ts_so_far
  FROM janky_latencies),
-- Determine the local minimum timestamp for janks thus far; this will allow
-- us to coalesce all later events up to the nearest local maximum.
range_starts AS (
  SELECT
    *,
    CASE
      WHEN start_ts <= 1 + LAG(max_end_ts_so_far) OVER (ORDER BY start_ts) THEN 0
      ELSE 1
    END AS range_start
  FROM ordered_jank_end_ts),
-- Assign an id to allow coalescing of individual slices.
range_groups AS (
  SELECT
    *,
    SUM(range_start) OVER (ORDER BY start_ts) AS range_group
  FROM range_starts)
-- Coalesce all slices within an interval.
SELECT
  range_group AS id,
  MIN(start_ts) AS ts,
  MAX(end_ts) - MIN(start_ts) AS dur
FROM range_groups
GROUP BY range_group;
