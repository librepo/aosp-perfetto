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
CREATE PERFETTO FUNCTION _ceil(d DOUBLE) RETURNS INT AS
SELECT cast_int!($d) + (cast_double!($d) > cast_int!($d));

-- To get the 50th pecentile vsync duration as the major refresh rate in the trace.
CREATE PERFETTO FUNCTION _vsync_dur_p50(vsync_name STRING) RETURNS LONG AS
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
CREATE PERFETTO FUNCTION _expected_dur_p50() RETURNS LONG AS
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

-- The table provides jank frame breakdown info.
-- For Googlers: more details in go/pixel-perf-metrics-missed-vsync.
CREATE PERFETTO TABLE android_frames_app_jank_breakdown(
  -- The major Expected Frametime Duration in milliseconds.
  EXPECTED_DUR_MS DOUBLE,
  -- The major VSYNC-app Duration in milliseconds.
  MAJOR_VSYNC_DUR_MS DOUBLE,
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
  jank_start_latency LONG,
  -- The duration between (end of DrawFrames() -  begin of Choreographer#doFrame()).
  jank_cpu_draw_time LONG,
  -- The duration that GPU spend for the frame.
  jank_gpu_draw_time LONG,
  -- The duration from VSYNC-app start to frame completed.
  jank_total_time LONG,
  -- The duration between (the end of Actual Timeline - the begin of Vsync-app).
  jank_overtime LONG,
  -- The vsync signal number that a jank frame missed.
  jank_missed_vsync INT
)
AS
WITH actual_slices AS (
  SELECT
    upid,
    CAST(name AS INT) AS frame_id,
    jank_type
  FROM actual_frame_timeline_slice
)
SELECT
  ROUND(_expected_dur_p50()/1e6, 1) AS EXPECTED_DUR_MS,
  ROUND(_vsync_dur_p50('VSYNC-sf')/1e6, 1) AS MAJOR_VSYNC_DUR_MS,
  frame_id, process, upid,
  track_id, ts, dur,
  jank_type,
  frame_start_latency AS jank_start_latency,
  frame_cpu_time AS jank_cpu_draw_time,
  frame_gpu_time AS jank_gpu_draw_time,
  frame_total_time AS jank_total_time,
  frame_overtime AS jank_overtime,
  _ceil(cast_double!(frame_overtime)/_vsync_dur_p50('VSYNC-sf')) AS jank_missed_vsync
FROM android_frame_timeline_breakdown
JOIN actual_slices USING (upid, frame_id)
WHERE jank_type GLOB '*App Deadline Missed*'
