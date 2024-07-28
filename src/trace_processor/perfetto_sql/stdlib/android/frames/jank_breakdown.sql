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

INCLUDE PERFETTO MODULE android.frames.per_frame_metrics;

-- To get the ceiling for the division of two integers.
CREATE PERFETTO FUNCTION _ceiling_div(x INT, y INT) RETURNS INT AS
SELECT CAST($x / $y AS INT) + (CAST($x AS DOUBLE) / CAST($y AS DOUBLE) > CAST($x / $y AS INT));

-- To get the 50th pecentile vsync duration as the major refresh rate in the trace.
CREATE PERFETTO FUNCTION _vsync_dur_pct50(vsync_name STRING) RETURNS LONG AS
WITH
  vsync_with_next_ts AS (
    SELECT *,
      LEAD(ts) OVER (ORDER BY ts) AS _next_ts
    FROM counter
    WHERE
      track_id = (
        SELECT id
        FROM process_counter_track
        WHERE name = $vsync_name
        LIMIT 1)
  ),
  vsync_with_next_ts_trim AS (
    SELECT *
    FROM vsync_with_next_ts
    -- Remove the first and last records.
    WHERE ts > (SELECT MIN(ts) FROM vsync_with_next_ts)
    AND ts < (SELECT MAX(ts) FROM vsync_with_next_ts)
  ),
  vsycn_dur AS (
    SELECT
      track_id,
      ts,
      value,
      (_next_ts - ts) AS dur,
      ROUND((_next_ts - ts) / 1e6, 1) AS dur_ms,
      NTILE(100) OVER (
        ORDER BY (_next_ts - ts)) AS percentile
    FROM vsync_with_next_ts_trim
  )
SELECT dur FROM vsycn_dur WHERE percentile = 50 LIMIT 1;

-- To get the current expected duration.
CREATE PERFETTO FUNCTION _expected_dur_pct50() RETURNS LONG AS
WITH expected_timeline_tb AS (
    SELECT name AS frame_id,
      upid,
      dur,
      ROUND((dur / 1e6), 1) AS dur_ms,
      NTILE(100) OVER (
          ORDER BY (dur)) AS percentile
    FROM expected_frame_timeline_slice
)
SELECT dur FROM expected_timeline_tb WHERE percentile = 50 LIMIT 1;

-- The table keeps the breakdown info of each jank frame. It breaks down the jank frame into several
-- parts: (1) start_latency; (2) cpu draw duration; (3) gpu draw duration; (4) total draw duration;
-- (5) overtime duration; (6) app missed vsync count.
-- For Googlers: more details in go/pixel-perf-metrics-missed-vsync.
CREATE PERFETTO TABLE android_frames_app_jank_breakdown(
  -- The major Expected Frametime Duration in milliseconds.
  EXPECTED_DUR_MS DOUBLE,
  -- The major VSYNC-app Duration in milliseconds.
  MAJOR_VSYNC_APP_MS DOUBLE,
  -- Frame id.
  frame_id INT,
  -- Process name of the jank frame.
  process STRING,
  -- Upid of the process.
  upid INT,
  -- Track id for the ActualTimeline slice of the jank frame.
  track_id INT,
  -- Timestamp for the ActualTimeline slice of the jank frame.
  ts LONG,
  -- Duration for the ActualTimeline slice of the jank frame.
  dur LONG,
  -- Jank type.
  jank_type STRING,
  -- jank_start_latency: (begin of Choreographer#doFrame() - begin of Expected Timeline).
  jank_start_latency DOUBLE,
  -- jank_cpu_dur: (end of DrawFrames() -  begin of Choreographer#doFrame()).
  jank_cpu_draw_dur DOUBLE,
  -- jank_gpu_dur: The duration that GPU spend for the frame.
  jank_gpu_draw_dur DOUBLE,
  -- jank_total_draw_dur: SUM(start_latency, cpu, gpu) - overlaop(cpu, gpu).
  jank_total_draw_dur DOUBLE,
  -- jank_overtime_dur: The end of Actual Timeline - the begin of Vsync-app.
  jank_overtime_dur DOUBLE,
  -- jank_missed_vsync: The vsync signal number that a jank frame missed.
  jank_missed_vsync INT
)
AS
SELECT
  ROUND(_expected_dur_pct50()/1e6, 1) AS EXPECTED_DUR_MS,
  ROUND(_vsync_dur_pct50('VSYNC-app')/1e6, 1) AS MAJOR_VSYNC_APP_MS,
  frame_id, process, upid,
  track_id, ts, dur,
  jank_type,
  (ts - exp_ts)/1e6 AS jank_start_latency,
  (dur - MAX(0, (ts + dur) - (draw_ts + draw_dur)))/1e6 AS jank_cpu_draw_dur,
  MAX(0, (ts + dur) - (draw_ts + draw_dur))/1e6 AS jank_gpu_draw_dur,
  (dur + ts - exp_ts)/1e6 AS jank_total_draw_dur,
  overtime/1e6 AS jank_overtime_dur,
  -- Take the ceiling of (overtime/vsync-dur) to get missed vsync count.
  _ceiling_div(overtime, _vsync_dur_pct50('VSYNC-app')) AS jank_missed_vsync
FROM (SELECT *, -overrun AS overtime FROM android_frames_overrun WHERE overrun < 0)
JOIN (SELECT cast_int!(name) AS frame_id, ts AS exp_ts FROM expected_frame_timeline_slice) USING(frame_id)
JOIN (SELECT cast_int!(name) AS frame_id, upid, ts, dur, track_id, jank_type FROM actual_frame_timeline_slice) USING(frame_id)
JOIN (SELECT upid, name AS process FROM process) USING(upid)
JOIN (
    SELECT frame_id, upid, draw_slice.ts AS draw_ts, draw_slice.dur AS draw_dur
    FROM android_frames_draw_frame draw_frame
    JOIN slice draw_slice ON (draw_frame.id = draw_slice.id)
  ) USING (frame_id, upid)
WHERE jank_type GLOB '*App Deadline Missed*'
