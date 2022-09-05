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
--
-- A collection of templated metrics related to continuous motion gestures that
-- have start, end and update events.
--
-- We define an update to be janky if comparing forwards or backwards (ignoring
-- coalesced updates) a given updates exceeds the duration of its predecessor or
-- successor by 50% of a vsync interval (defaulted to 60 FPS).
--
-- WARNING: This metric should not be used as a source of truth. It is under
--          active development and the values & meaning might change without
--          notice.

-- A simple table that checks the time between VSync (this can be used to
-- determine if we're refreshing at 90 FPS or 60 FPS.
--
-- Note: In traces without the "Java" category there will be no VSync
--       TraceEvents and this table will be empty.

SELECT RUN_METRIC('chrome/jank_utilities.sql');

-- Select non-coalesced scroll events from InputLatency.
DROP VIEW IF EXISTS scroll_input_latency;
CREATE VIEW scroll_input_latency
AS
SELECT
  slice_id,
  ts as ts,
  EXTRACT_ARG(arg_set_id, "chrome_latency_info.gesture_scroll_id") as gesture_scroll_id,
  CASE 
     WHEN slice.name = "InputLatency::GestureScrollBegin" THEN "GESTURE_SCROLL_BEGIN"
     WHEN slice.name = "InputLatency::GestureScrollUpdate" THEN "GESTURE_SCROLL_UPDATE"
  END as event_type
FROM slice
WHERE name in ("InputLatency::GestureScrollBegin", "InputLatency::GestureScrollUpdate") AND
      EXTRACT_ARG(arg_set_id, "chrome_latency_info.is_coalesced") = 0;

-- Select scroll events from EventLatency.
DROP VIEW IF EXISTS scroll_event_latency;
CREATE VIEW scroll_event_latency
AS
SELECT
  name,
  id as slice_id,
  track_id,
  ts,
  dur,
 EXTRACT_ARG(arg_set_id, "event_latency.event_type") as event_type
FROM slice
WHERE 
  name = "EventLatency" AND
  event_type in (
    "GESTURE_SCROLL_BEGIN", "GESTURE_SCROLL_UPDATE",
    "INERTIAL_GESTURE_SCROLL_UPDATE", "FIRST_GESTURE_SCROLL_UPDATE");

-- Join scroll events from EventLatency with scroll events from InputLatency.
DROP VIEW IF EXISTS scroll_event_latency_with_scroll_id;
CREATE VIEW scroll_event_latency_with_scroll_id
AS
SELECT
  scroll_input_latency.gesture_scroll_id as gesture_scroll_id,
  scroll_event_latency.*
FROM scroll_event_latency JOIN scroll_input_latency
ON scroll_event_latency.ts = scroll_input_latency.ts AND
CASE
  WHEN scroll_event_latency.event_type in 
    ("INERTIAL_GESTURE_SCROLL_UPDATE", "FIRST_GESTURE_SCROLL_UPDATE")
    THEN scroll_input_latency.event_type = "GESTURE_SCROLL_UPDATE"
  ELSE scroll_event_latency.event_type = scroll_input_latency.event_type
END;

DROP VIEW IF EXISTS begins;
CREATE VIEW begins
AS
SELECT * 
FROM scroll_event_latency_with_scroll_id
WHERE event_type  = "GESTURE_SCROLL_BEGIN";

-- Add begin.ts column to all non-begin events.
DROP VIEW IF EXISTS scroll_event_latency_with_begins;
CREATE VIEW scroll_event_latency_with_begins
AS
SELECT
  begins.ts as begin_ts,
  scroll_event_latency_with_scroll_id.*
FROM scroll_event_latency_with_scroll_id INNER JOIN begins
ON scroll_event_latency_with_scroll_id.gesture_scroll_id = begins.gesture_scroll_id AND
   scroll_event_latency_with_scroll_id.slice_id != begins.slice_id;

-- Note: Must be a TABLE because it uses a window function which can behave
--       strangely in views.
DROP TABLE IF EXISTS vsync_intervals;
CREATE TABLE vsync_intervals AS
SELECT
  slice_id,
  ts,
  dur,
  track_id,
  LEAD(ts) OVER(PARTITION BY track_id ORDER BY ts) - ts AS time_to_next_vsync
FROM slice
WHERE name = "VSync"
ORDER BY track_id, ts;

-- Creates table where each event contains info about it's previous and next events.
-- We consider only previous and next events from the same scroll id 
-- to don't calculate a jank between different scrolls. 
-- We also compute the average Vysnc interval of the
-- gesture (hopefully this would be either 60 FPS for the whole gesture or 90
-- FPS but that isn't always the case). If the trace doesn't contain the VSync
-- TraceEvent we just fall back on assuming its 60 FPS (this is the 1.6e+7 in
-- the COALESCE which corresponds to 16 ms or 60 FPS). 
--
-- Note: Must be a TABLE because it uses a window function which can behave
--       strangely in views.
DROP TABLE IF EXISTS scroll_event_latency_with_neighbours;
CREATE TABLE scroll_event_latency_with_neighbours
AS
SELECT 
*,
LEAD(slice_id) OVER sorted_events AS next_id,
LEAD(ts) OVER sorted_events AS next_ts,
LEAD(dur) OVER sorted_events AS next_dur,
LAG(slice_id) OVER sorted_events AS prev_id,
LAG(ts) OVER sorted_events AS prev_ts,
LAG(dur) OVER sorted_events AS prev_dur,
COALESCE((
      SELECT
        CAST(AVG(time_to_next_vsync) AS FLOAT)
      FROM vsync_intervals in_query
      WHERE
        time_to_next_vsync IS NOT NULL AND
        in_query.ts > begin_ts AND
        in_query.ts < ts
    ), 1e+9 / 60) AS avg_vsync_interval
FROM scroll_event_latency_with_begins
WINDOW sorted_events AS (PARTITION BY gesture_scroll_id ORDER BY slice_id ASC, ts ASC);

-- Creates a view where each event contains information about whether it is janky 
-- with respect to previous and next events within the same scroll.
DROP VIEW IF EXISTS scroll_event_latency_jank;
CREATE VIEW scroll_event_latency_jank
AS
SELECT 
-- We are passing the same gesture_scroll_id since we partitioned events by gesture_scroll_id in the previous table.
IsJankyFrame(gesture_scroll_id, gesture_scroll_id, next_ts,
  begin_ts, next_ts, dur / avg_vsync_interval, next_dur / avg_vsync_interval) as next_jank,
IsJankyFrame(gesture_scroll_id, gesture_scroll_id, prev_ts,
  begin_ts, prev_ts, dur / avg_vsync_interval, prev_dur / avg_vsync_interval) as prev_jank,
*
FROM scroll_event_latency_with_neighbours;
