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

INCLUDE PERFETTO MODULE android.startup.startups;
INCLUDE PERFETTO MODULE android.frames.timeline;
INCLUDE PERFETTO MODULE slices.with_context;

CREATE PERFETTO VIEW _do_frame_with_ts AS
  SELECT
    frame_id,
    ts,
    ui_thread_utid AS utid,
    draw_frame_id
  FROM android_frames
  JOIN slice ON (do_frame_id = id);

-- Get Time To Initial Display of the startup calculated as time between the
-- startup started and the first frame that was started by Choreographer on the
-- UI thread of the startup finished drawing.
-- TTID (https://developer.android.com/topic/performance/vitals/launch-time#time-initial)
-- Googlers: see go/android-performance-metrics-glossary for details.
CREATE PERFETTO TABLE _ttid AS
  -- First `DrawFrame` on Render Thread after the startup.
WITH first_frame_for_startup AS (
  SELECT
    startup_id,
    s.ts AS startup_ts,
    draw_frame_id
  FROM android_startup_threads s
  JOIN _do_frame_with_ts d ON (s.utid = d.utid AND s.ts <= d.ts)
  WHERE is_main_thread = 1 AND thread_name NOT GLOB '*splashscreen*'
  GROUP BY startup_id
  ORDER BY startup_id, d.ts)
SELECT
  startup_id,
  draw_frame_id,
  ts + dur - startup_ts AS ttid
FROM first_frame_for_startup
JOIN slice ON (slice.id = draw_frame_id);

-- Get Time To Full Display of the startup calculated as time between the
-- startup started and the first frame that was started by Choreographer after
-- the `reportFullyDrawn()` slice on the UI thread of the startup finished
-- drawing.
-- TTFD (https://developer.android.com/topic/performance/vitals/launch-time#retrieve-TTFD)
-- Googlers: see go/android-performance-metrics-glossary for details.
CREATE PERFETTO TABLE _ttfd AS
-- First `reportFullyDrawn` slice for each startup.
WITH first_report_fully_drawn_for_startup AS (
  SELECT
  startup_id
  s.ts AS startup_ts
  t.ts + t.dur AS report_fully_drawn_end
  s.utid
FROM android_startup_threads s
JOIN thread_slice t ON (s.utid = t.utid AND t.ts >= s.ts)
WHERE name GLOB "reportFullyDrawn*" AND is_main_thread = 1
GROUP BY startup_id
ORDER BY startup_id, t.ts),
-- After the first `reportFullyDrawn` find the first `Choreographer#DoFrame` on
-- the UI thread and it's first `DrawFrame` on Render Thread.
first_frame_after_report_for_startup AS (
  SELECT
    startup_id,
    startup_ts,
    draw_frame_id
  FROM first_report_fully_drawn_for_startup s
  JOIN _do_frame_with_ts f ON (s.utid = f.utid AND f.ts > report_fully_drawn_end)
  GROUP BY startup_id
  ORDER BY startup_id, f.ts
)
-- Get TTFD as the difference between the start of the startup and the end of
-- `DrawFrame` slice we previously found.
SELECT
  startup_id,
  draw_frame_id,
  ts + dur - startup_ts AS ttfd
FROM first_frame_after_report_for_startup
JOIN slice ON (slice.id = draw_frame_id);

-- Startup metric defintions, which focus on the observable time range:
-- TTID - Time To Initial Display
-- * https://developer.android.com/topic/performance/vitals/launch-time#time-initial
-- * end of first RenderThread.DrawFrame - bindApplication
-- TTFD - Time To Full Display
-- * https://developer.android.com/topic/performance/vitals/launch-time#retrieve-TTFD
-- * end of next RT.DrawFrame, after reportFullyDrawn called - bindApplication
-- Googlers: see go/android-performance-metrics-glossary for details.
CREATE PERFETTO TABLE android_cold_startups(
  -- Startup id.
  startup_id INT,
  -- Time to initial display (TTID)
  time_to_inital_display INT,
  -- Time to fully display (TTFD)
  time_to_full_display INT
) AS
SELECT 
  startup_id, 
  ttid AS time_to_inital_display, 
  ttfd AS time_to_full_display
FROM android_startups
LEFT JOIN _ttid USING (startup_id)
LEFT JOIN _ttfd USING (startup_id);
