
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

-- Function: vsync_dur_pct50(vsync_track_name)
--           To calculate the missed vsync count for each jank frame, create a function to get the
--           major refresh rate in the trace.
CREATE OR REPLACE PERFETTO FUNCTION vsync_dur_pct50(vsync_name STRING) RETURNS FLOAT AS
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

-- Function: expected_dur_pct50()
--           Crate a function for presenting the current expected duration to the user.
CREATE OR REPLACE PERFETTO FUNCTION expected_dur_pct50() RETURNS FLOAT AS
WITH expected_timeline_tb AS (
    SELECT name AS frame_id
      , upid
      , ROUND((dur / 1e6), 1) AS dur_ms
      , NTILE(100) OVER (
          ORDER BY (dur)) AS percentile
    FROM expected_frame_timeline_slice
)
SELECT dur_ms FROM expected_timeline_tb WHERE percentile = 50 LIMIT 1;

-- Table: app_jank_breakdown
--        Breakdown a jank frame into several paritions: (1) start_latency; (2) cpu draw duration;
--        (3) gpu draw duration. Handle the overlapped time between cpu and gpu to come out the
--        total draw duration and overtime duration. Then, calculate how many vsync does a jank
--        frame missed.
DROP TABLE IF EXISTS app_jank_breakdown;
CREATE PERFETTO TABLE app_jank_breakdown AS
WITH
  all_deadline_missed_tb AS (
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
    SELECT
      proc, upid, frame_id, jank_type, track_id, ts, dur, display_token, layer_name, MAX(ts + dur)
    FROM all_deadline_missed_tb
    GROUP BY frame_id, upid
  ),
  dur_start_latency_tb AS (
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
      s.track_id, s.ts, s.dur
      , s.upid, s.proc, s.frame_id, s.jank_type
      , expected_dur_pct50() AS EXPECTED_DUR_MS
      , vsync_dur_pct50('VSYNC-app') AS IDEAL_VSYNC_APP_MS
      , s.start_latency/1e6 AS jank_start_latency
      , f.draw_dur/1e6 AS jank_cpu_draw_dur
      , g.gpu_dur/1e6 AS jank_gpu_draw_dur
      , (s.start_latency + s.dur)/1e6 AS jank_total_draw_dur
      , (s.start_latency + s.dur - expected_dur)/1e6 AS jank_overtime_dur
      , CAST((s.start_latency + s.dur - expected_dur)/1e6/vsync_dur_pct50('VSYNC-app') + 1 AS INT) AS jank_missed_vsync
    FROM dur_start_latency_tb AS s
    LEFT JOIN dur_framedrawing_tb AS f
      USING (upid, frame_id)
    LEFT JOIN dur_gpuwork_tb AS g
      USING (upid, frame_id)
  )
SELECT
  track_id, ts, dur
  , upid, proc, frame_id, jank_type
  , EXPECTED_DUR_MS, IDEAL_VSYNC_APP_MS
  , jank_start_latency
  , jank_cpu_draw_dur
  , jank_gpu_draw_dur
  , jank_total_draw_dur
  , jank_overtime_dur
  , jank_missed_vsync
FROM all_metrics_tb
WHERE jank_missed_vsync > 0;
