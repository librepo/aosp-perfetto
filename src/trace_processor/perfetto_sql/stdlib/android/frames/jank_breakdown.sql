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

INCLUDE PERFETTO MODULE android.frames.jank_type;
INCLUDE PERFETTO MODULE android.frames.per_frame_metrics;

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
      (_next_ts - ts) AS dur
    FROM vsync_with_next_ts_trim
  )
SELECT cast_int!(PERCENTILE(dur, 50)) AS vsync_p50 FROM vsycn_dur;

-- To get the current expected duration.
CREATE PERFETTO FUNCTION _expected_app_dur_p50() RETURNS LONG AS
SELECT cast_int!(PERCENTILE(dur, 50)) AS dur_p50
FROM expected_frame_timeline_slice
JOIN (SELECT upid, name AS process_name FROM process) USING (upid)
WHERE process_name NOT GLOB '*surfaceflinger';


-- The table provides jank frame breakdown info.
-- For Googlers: more details in go/pixel-perf-metrics-missed-vsync.
CREATE PERFETTO TABLE _android_frame_jank_breakdown(
  -- Frame id.
  frame_id INT,
  -- Frame count with the same frame_id.
  frame_count INT,
  -- Process name of the jank frame.
  process_name STRING,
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
  jank_cpu_time LONG,
  -- The duration that GPU spend for the frame.
  jank_gpu_time LONG,
  -- The duration from VSYNC-app start to frame completed.
  jank_total_time LONG,
  -- The duration between (the end of Actual Timeline - the begin of Vsync-app).
  jank_overtime LONG,
  -- The vsync signal number that a jank frame missed.
  jank_missed_vsync INT,
  -- The device expected frametime duration.
  app_work_duration LONG,
  -- The major VSYNC-app duration.
  major_vsync_dur LONG
)
AS
SELECT
  frame_id, frame_count, process_name, upid,
  f.act_track_id AS track_id,
  ts, dur,
  jank_type,
  total_time AS jank_total_time,
  app_vsync_delay AS jank_start_latency,
  cpu_time AS jank_cpu_time,
  gpu_time AS jank_gpu_time,
  overtime AS jank_overtime,
  _ceil(cast_double!(overtime)/_vsync_dur_p50('VSYNC-sf')) AS jank_missed_vsync,
  _expected_app_dur_p50() AS app_work_duration,
  _vsync_dur_p50('VSYNC-sf') AS major_vsync_dur
FROM _android_frame_breakdown f
JOIN (SELECT id, jank_type, track_id, ts, dur FROM actual_frame_timeline_slice) act ON (act.id = f.act_slice_id)
JOIN (SELECT DISTINCT upid, name AS process_name FROM process) p USING (upid)
WHERE android_is_app_jank_type(jank_type);
