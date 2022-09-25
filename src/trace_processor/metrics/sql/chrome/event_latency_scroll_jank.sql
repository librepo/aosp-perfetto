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
-- coalesced and not shown on the screen updates) a given updates exceeds the duration 
-- of its predecessor or successor by 50% of a vsync interval (defaulted to 60 FPS).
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
SELECT RUN_METRIC('chrome/event_lantency_to_breakdowns.sql');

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

-- Creates table view where each EventLatency event has it's last breakdown
DROP VIEW IF EXISTS last_breakdowns_for_event_latency;
CREATE VIEW last_breakdowns_for_event_latency
AS
SELECT 
  event_latency_id,
  MAX(ts) as last_breakdown_ts,
  name as last_breakdown_name
FROM event_latency_breakdowns
GROUP BY event_latency_id;

-- Select "SubmitCompositorFrameToPresentationCompositorFrame" breakdowns. 
DROP VIEW IF EXISTS shown_on_display_breakdowns;
CREATE VIEW shown_on_display_breakdowns
AS
SELECT *
FROM slices
WHERE name = "SubmitCompositorFrameToPresentationCompositorFrame";

-- Creates table view where each EventLatency event has it's upid
DROP VIEW IF EXISTS event_latency_with_track;
CREATE VIEW event_latency_with_track
AS
SELECT 
  slice.*,
  process_track.upid as upid
FROM slice INNER JOIN process_track
ON slice.track_id = process_track.id 
WHERE slice.name = "EventLatency";

-- Select scroll events from EventLatency.
DROP VIEW IF EXISTS scroll_event_latency;
CREATE VIEW scroll_event_latency
AS
SELECT
  event_latency_with_track.id,
  event_latency_with_track.track_id,
  event_latency_with_track.upid,
  event_latency_with_track.ts,
  event_latency_with_track.dur,
 EXTRACT_ARG(event_latency_with_track.arg_set_id, "event_latency.event_type") as event_type
FROM event_latency_with_track
WHERE 
  event_type in ("GESTURE_SCROLL_BEGIN", "GESTURE_SCROLL_UPDATE", "INERTIAL_GESTURE_SCROLL_UPDATE", "FIRST_GESTURE_SCROLL_UPDATE");

-- Select non coalesced scroll EventLatency events.
-- We define a coalesced event as an event whose last breakdown is "RendererCompositorFinishedToTermination". 
-- But this logic is not applied for begin events.
DROP VIEW IF EXISTS not_scroll_event_latency;
CREATE VIEW not_scroll_event_latency
AS
SELECT
  scroll_event_latency.*,
  last_breakdowns_for_event_latency.last_breakdown_name as last_breakdown_name
FROM scroll_event_latency INNER JOIN last_breakdowns_for_event_latency
ON last_breakdowns_for_event_latency.event_latency_id = scroll_event_latency.id
WHERE 
  last_breakdowns_for_event_latency.last_breakdown_name != "RendererCompositorFinishedToTermination" OR
  event_type = "GESTURE_SCROLL_BEGIN";

-- Select only events that were shown on the screen.
-- Event was shown on the screen if and only if 
-- it has a "SubmitCompositorFrameToPresentationCompositorFrame" breakdown.
DROP VIEW IF EXISTS filtered_scroll_event_latency;
CREATE VIEW filtered_scroll_event_latency
AS
SELECT 
  not_scroll_event_latency.*,
  shown_on_display_breakdowns.ts as ts_before_show_on_screen 
FROM not_scroll_event_latency LEFT JOIN shown_on_display_breakdowns
ON not_scroll_event_latency.track_id = shown_on_display_breakdowns.track_id
WHERE shown_on_display_breakdowns.track_id IS NOT NULL OR not_scroll_event_latency.event_type = "GESTURE_SCROLL_BEGIN";

-- Select begin events and it's next begin event witin the same process (same upid).
--
-- Note: Must be a TABLE because it uses a window function which can behave
--       strangely in views.
DROP TABLE IF EXISTS scroll_event_latency_begins_with_duplicates;
CREATE TABLE scroll_event_latency_begins_with_duplicates
AS
SELECT 
  *,
  LEAD(ts) OVER sorted_begins AS next_begin_ts
FROM filtered_scroll_event_latency 
WHERE event_type = "GESTURE_SCROLL_BEGIN"
WINDOW sorted_begins AS (PARTITION BY upid ORDER BY ts ASC);

-- Some events can be spurious and duplicated.
-- Here we select only one event from the duplicates.
DROP VIEW IF EXISTS scroll_event_latency_begins;
CREATE VIEW scroll_event_latency_begins
AS
SELECT * 
FROM scroll_event_latency_begins_with_duplicates
WHERE next_begin_ts is NULL or next_begin_ts != ts;

-- For each scroll update event finds it's begin event.
-- Pair [upid, next_begin_ts] represent a gesture key. 
DROP VIEW IF EXISTS scroll_event_latency_updates;
CREATE VIEW scroll_event_latency_updates
AS
SELECT 
  filtered_scroll_event_latency.*,
  filtered_scroll_event_latency.ts_before_show_on_screen - filtered_scroll_event_latency.ts as dur_befor_show_on_screen,
  scroll_event_latency_begins.ts as begin_ts,
  scroll_event_latency_begins.next_begin_ts as next_begin_ts
FROM filtered_scroll_event_latency LEFT JOIN scroll_event_latency_begins 
ON filtered_scroll_event_latency.ts >= scroll_event_latency_begins.ts AND
   (filtered_scroll_event_latency.ts < next_begin_ts OR next_begin_ts is NULL) AND
   filtered_scroll_event_latency.upid = scroll_event_latency_begins.upid
WHERE filtered_scroll_event_latency.id != scroll_event_latency_begins.id AND
      filtered_scroll_event_latency.event_type != "GESTURE_SCROLL_BEGIN";

-- Find the last EventLatency scroll update event in the scroll.
-- We will use the last EventLatency event insted of "InputLatency::GestureScrollEnd" event.
DROP VIEW IF EXISTS scroll_event_latency_updates_ends;
CREATE VIEW scroll_event_latency_updates_ends
AS
SELECT 
  id,
  upid, 
  begin_ts,
  ts,
  dur,
  MAX(ts + dur) as end_ts
FROM scroll_event_latency_updates
GROUP BY upid, begin_ts;

DROP VIEW IF EXISTS scroll_event_latency_updates_with_ends;
CREATE VIEW scroll_event_latency_updates_with_ends
AS
SELECT
  scroll_event_latency_updates.*,
  scroll_event_latency_updates_ends.end_ts as end_ts
FROM scroll_event_latency_updates LEFT JOIN scroll_event_latency_updates_ends
ON scroll_event_latency_updates.upid = scroll_event_latency_updates_ends.upid AND
  scroll_event_latency_updates.begin_ts = scroll_event_latency_updates_ends.begin_ts;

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
  LEAD(id) OVER sorted_events AS next_id,
  LEAD(ts) OVER sorted_events AS next_ts,
  LEAD(dur) OVER sorted_events AS next_dur,
  LAG(id) OVER sorted_events AS prev_id,
  LAG(ts) OVER sorted_events AS prev_ts,
  LAG(dur) OVER sorted_events AS prev_dur,
  COALESCE((
      SELECT
        CAST(AVG(time_to_next_vsync) AS FLOAT)
      FROM vsync_intervals in_query
      WHERE
        time_to_next_vsync IS NOT NULL AND
        in_query.ts > begin_ts AND
        in_query.ts < end_ts
    ), 1e+9 / 60) AS avg_vsync_interval
FROM scroll_event_latency_updates_with_ends
WINDOW sorted_events AS (PARTITION BY upid, next_begin_ts ORDER BY id ASC, ts ASC);

-- Creates a view where each event contains information about whether it is janky
-- with respect to previous and next events within the same scroll.
DROP VIEW IF EXISTS scroll_event_latency_jank;
CREATE VIEW scroll_event_latency_jank
AS
SELECT
  IsJankyFrame(begin_ts, begin_ts, next_ts,
    begin_ts, end_ts, dur / avg_vsync_interval, next_dur / avg_vsync_interval) as next_jank,
  IsJankyFrame(begin_ts, begin_ts, prev_ts,
    begin_ts, end_ts, dur / avg_vsync_interval, prev_dur / avg_vsync_interval) as prev_jank,
  scroll_event_latency_with_neighbours.*
FROM scroll_event_latency_with_neighbours;
