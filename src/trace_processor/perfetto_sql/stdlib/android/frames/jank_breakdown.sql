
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

-- Function: _vsync_dur_pct50(vsync_track_name)
--           To calculate the missed vsync count for each jank frame, create a function to get the
--           major refresh rate in the trace.
CREATE PERFETTO FUNCTION _vsync_dur_pct50(vsync_name STRING) RETURNS FLOAT AS
WITH
  vsync_with_next_ts AS (
    SELECT *,
      LEAD(id) OVER (ORDER BY id, ts) AS _next_id,
      LEAD(ts) OVER (ORDER BY id, ts) AS _next_ts
    FROM counter
    WHERE
      track_id IN (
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
SELECT dur_ms FROM vsycn_dur WHERE percentile = 50 LIMIT 1;

-- Function: _expected_dur_pct50() is a function to get the current expected duration.
CREATE PERFETTO FUNCTION _expected_dur_pct50() RETURNS FLOAT AS
WITH expected_timeline_tb AS (
    SELECT name AS frame_id
      , upid
      , ROUND((dur / 1e6), 1) AS dur_ms
      , NTILE(100) OVER (
          ORDER BY (dur)) AS percentile
    FROM expected_frame_timeline_slice
)
SELECT dur_ms FROM expected_timeline_tb WHERE percentile = 50 LIMIT 1;

-- The table: android_frames_app_jank_breakdown is to break down a jank frame into several
-- parts: (1) start_latency; (2) cpu draw duration; (3) gpu draw duration. And then handle the
-- overlapped time between cpu and gpu drawing time to get the (4) total draw duration. Then
-- (5) the overtime duration which is measuring (the draw completed time - the end of the expected
-- time). The final one (6) app missed vsync count is calculate how many vsync does a jank frame
-- missed.
CREATE PERFETTO TABLE android_frames_app_jank_breakdown(
  -- The major Expected Frametime Duration in milliseconds.
  EXPECTED_DUR_MS FLOAT,
  -- The major VSYNC-app Duration in milliseconds.
  STD_VSYNC_APP_MS FLOAT,
  -- Track id for the ActualTimeline slice of the jank frame.
  track_id INT,
  -- Timestamp for the ActualTimeline slice of the jank frame.
  ts INT,
  -- Duration for the ActualTimeline slice of the jank frame.
  dur INT,
  -- Upid of process is to associate the jank info to the process.
  upid INT,
  -- Process name of the jank frame.
  proc STRING,
  -- Frame id.
  frame_id STRING,
  -- Jank type.
  jank_type STRING,
  -- jank_start_latency: (begin of Choreographer#doFrame() - begin of Expected Timeline).
  jank_start_latency FLOAT,
  -- jank_cpu_dur: (end of DrawFrames() -  begin of Choreographer#doFrame()).
  jank_cpu_draw_dur FLOAT,
  -- jank_gpu_dur: The duration that GPU spend for the frame.
  jank_gpu_draw_dur FLOAT,
  -- jank_total_draw_dur: SUM(start_latency, cpu, gpu) - overlaop(cpu, gpu).
  jank_total_draw_dur FLOAT,
  -- jank_overtime_dur: The end of Actual Timeline - the begin of Vsync-app.
  jank_overtime_dur FLOAT,
  -- jank_missed_vsync: The vsync signal number that a jank frame missed.
  jank_missed_vsync INT
)
AS
WITH
  all_deadline_missed_tb AS (
    -- Get the list of all deadline missed frames.
    SELECT
      process.name AS proc,
      upid,
      a.name AS frame_id,
      jank_type,
      track_id,
      ts,
      dur,
      display_frame_token AS display_token,
      layer_name
    FROM actual_frame_timeline_slice AS a
    LEFT JOIN process
      USING (upid)
    WHERE a.jank_type GLOB '*App Deadline Missed*'
  ),
  expected_timeline_tb AS (
    SELECT name AS frame_id, ts AS expected_ts, dur AS expected_dur, upid
    FROM expected_frame_timeline_slice
  ),
  dedup_actual_by_endtime_tb AS (
    -- Use MAX() function to keep only the latest timestamp of the frames with the same frame id.
    SELECT
      proc, upid, frame_id, jank_type, track_id, ts, dur, display_token, layer_name, MAX(ts + dur)
    FROM all_deadline_missed_tb
    GROUP BY frame_id, upid
  ),
  dur_start_latency_tb AS (
    -- Generate the start_latency column by (the begin of the last frame - the begin of expected
    -- timeline).
    SELECT
      proc,
      upid,
      frame_id,
      ts - expected_ts AS start_latency,
      jank_type,
      track_id,
      ts,
      dur,
      expected_dur
    FROM dedup_actual_by_endtime_tb
    LEFT JOIN expected_timeline_tb
      USING (frame_id, upid)
  ),
  drawframes_slices AS (
    SELECT name, track_id, ts, dur
    FROM slice
    WHERE name GLOB '*DrawFrames*' AND depth = 0
  ),
  dedup_drawframes_by_starttime_tb AS (
    -- Extract the frame id information for the DrawFrames slice which is on the RenderThread.
    SELECT REPLACE(name, 'DrawFrames ', '') AS frame_id, name, MAX(ts) AS draw_ts, dur AS draw_dur
    FROM drawframes_slices
    GROUP BY name
  ),
  dur_framedrawing_tb AS (
    SELECT
      a.proc,
      a.upid,
      a.frame_id,
      d.draw_ts + d.draw_dur - a.ts AS draw_dur,
      a.jank_type,
      d.name,
      a.track_id,
      a.ts,
      a.dur
    FROM dedup_actual_by_endtime_tb AS a
    LEFT JOIN dedup_drawframes_by_starttime_tb AS d
      USING (frame_id)
  ),
  dur_gpuwork_tb AS (
    SELECT
      a.proc,
      a.upid,
      a.frame_id,
      MAX(0, (ts + dur) - (draw_ts + draw_dur)) AS gpu_dur,
      a.track_id,
      a.ts,
      a.dur
    FROM dedup_actual_by_endtime_tb AS a
    LEFT JOIN dedup_drawframes_by_starttime_tb AS d
      USING (frame_id)
  ), all_metrics_tb AS (
    SELECT
      _expected_dur_pct50() AS EXPECTED_DUR_MS
      , _vsync_dur_pct50('VSYNC-app') AS STD_VSYNC_APP_MS
      , s.track_id, s.ts, s.dur
      , s.upid, s.proc, s.frame_id, s.jank_type
      , s.start_latency/1e6 AS jank_start_latency
      , f.draw_dur/1e6 AS jank_cpu_draw_dur
      , g.gpu_dur/1e6 AS jank_gpu_draw_dur
      , (s.start_latency + s.dur)/1e6 AS jank_total_draw_dur
      , (s.start_latency + s.dur - expected_dur)/1e6 AS jank_overtime_dur
      , CAST((s.start_latency + s.dur - expected_dur)/1e6/_vsync_dur_pct50('VSYNC-app') + 1 AS INT) AS jank_missed_vsync
    FROM dur_start_latency_tb AS s
    LEFT JOIN dur_framedrawing_tb AS f
      USING (upid, frame_id)
    LEFT JOIN dur_gpuwork_tb AS g
      USING (upid, frame_id)
  )
SELECT
  EXPECTED_DUR_MS, STD_VSYNC_APP_MS
  , track_id, ts, dur
  , upid, proc, frame_id, jank_type
  , jank_start_latency
  , jank_cpu_draw_dur
  , jank_gpu_draw_dur
  , jank_total_draw_dur
  , jank_overtime_dur
  , jank_missed_vsync
FROM all_metrics_tb
WHERE jank_missed_vsync > 0;
