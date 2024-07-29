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

SELECT RUN_METRIC('android/process_metadata.sql');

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

DROP VIEW IF EXISTS splitted_jank_type_timeline;
CREATE PERFETTO VIEW splitted_jank_type_timeline AS
WITH RECURSIVE split_jank_type AS (
  SELECT
    upid,
    name,
    present_type,
    '' AS jank_type,
    jank_type || ', ' AS unparsed
  FROM actual_frame_timeline_slice
  UNION ALL
  SELECT
    upid,
    name,
    present_type,
    substr(unparsed, 1, instr(unparsed, ',')-1) AS jank_type,
    substr(unparsed, instr(unparsed, ',')+2) AS unparsed
  FROM split_jank_type
  WHERE unparsed != ''
)
SELECT
  upid,
  name AS vsync,
  present_type,
  jank_type
FROM split_jank_type
WHERE jank_type != '';

DROP VIEW IF EXISTS android_frame_timeline_metric_per_process;
CREATE PERFETTO VIEW android_frame_timeline_metric_per_process AS
WITH frames AS (
  SELECT
    process.upid,
    process.name AS process_name,
    timeline.name AS vsync,
    jank_type GLOB '*App Deadline Missed*' AS missed_app_frame,
    jank_type GLOB '*SurfaceFlinger CPU Deadline Missed*'
      OR jank_type GLOB '*SurfaceFlinger GPU Deadline Missed*'
      OR jank_type GLOB '*SurfaceFlinger Scheduling*'
      OR jank_type GLOB '*Prediction Error*'
      OR jank_type GLOB '*Display HAL*' AS missed_sf_frame,
    jank_type GLOB '*App Deadline Missed*'
      OR jank_type GLOB '*SurfaceFlinger CPU Deadline Missed*'
      OR jank_type GLOB '*SurfaceFlinger GPU Deadline Missed*'
      OR jank_type GLOB '*SurfaceFlinger Scheduling*'
      OR jank_type GLOB '*Prediction Error*'
      OR jank_type GLOB '*Display HAL*'
      OR jank_type GLOB '*Dropped Frame*' AS missed_frame,
    jank_type GLOB '*Dropped Frame*' AS dropped_frame,
    -- discard dropped frame duration as it is not a meaningful value
    IIF(jank_type GLOB '*Dropped Frame*', NULL, dur) AS dur,
    IIF(jank_type GLOB '*Dropped Frame*', NULL, dur / 1e6) AS dur_ms
  FROM actual_frame_timeline_slice timeline
  JOIN process USING (upid))
SELECT
  upid,
  process_name,
  process_metadata.metadata AS process_metadata,
  COUNT(DISTINCT(vsync)) AS total_frames,
  COUNT(DISTINCT(IIF(missed_app_frame, vsync, NULL))) AS missed_app_frames,
  COUNT(DISTINCT(IIF(missed_sf_frame, vsync, NULL))) AS missed_sf_frames,
  COUNT(DISTINCT(IIF(missed_frame, vsync, NULL))) AS missed_frames,
  COUNT(DISTINCT(IIF(dropped_frame, vsync, NULL))) AS dropped_frames,
  CAST(PERCENTILE(dur, 50) AS INTEGER) AS frame_dur_p50,
  CAST(PERCENTILE(dur, 90) AS INTEGER) AS frame_dur_p90,
  CAST(PERCENTILE(dur, 95) AS INTEGER) AS frame_dur_p95,
  CAST(PERCENTILE(dur, 99) AS INTEGER) AS frame_dur_p99,
  PERCENTILE(dur_ms, 50) AS frame_dur_ms_p50,
  PERCENTILE(dur_ms, 90) AS frame_dur_ms_p90,
  PERCENTILE(dur_ms, 95) AS frame_dur_ms_p95,
  PERCENTILE(dur_ms, 99) AS frame_dur_ms_p99,
  CAST(AVG(dur) AS INTEGER) AS frame_dur_avg,
  MAX(dur) AS frame_dur_max
FROM frames
JOIN process_metadata USING (upid)
GROUP BY upid, process_name;

DROP VIEW IF EXISTS android_frame_timeline_metric_output;
CREATE PERFETTO VIEW android_frame_timeline_metric_output AS
WITH per_jank_type_metric AS (
  SELECT
    jank_type,
    COUNT(DISTINCT(vsync)) AS total_count,
    COUNT(DISTINCT(IIF(present_type = 'Unspecified Present', vsync, NULL))) AS present_unspecified_count,
    COUNT(DISTINCT(IIF(present_type = 'On-time Present', vsync, NULL))) AS present_on_time_count,
    COUNT(DISTINCT(IIF(present_type = 'Late Present', vsync, NULL))) AS present_late_count,
    COUNT(DISTINCT(IIF(present_type = 'Early Present', vsync, NULL))) AS present_early_count,
    COUNT(DISTINCT(IIF(present_type = 'Dropped Frame', vsync, NULL))) AS present_dropped_count,
    COUNT(DISTINCT(IIF(present_type = 'Unknown Present', vsync, NULL))) AS present_unknown_count
  FROM splitted_jank_type_timeline
  GROUP BY jank_type
),
per_process_jank_type_metric AS (
  SELECT
    upid,
    jank_type,
    COUNT(DISTINCT(vsync)) AS total_count,
    COUNT(DISTINCT(IIF(present_type = 'Unspecified Present', vsync, NULL))) AS present_unspecified_count,
    COUNT(DISTINCT(IIF(present_type = 'On-time Present', vsync, NULL))) AS present_on_time_count,
    COUNT(DISTINCT(IIF(present_type = 'Late Present', vsync, NULL))) AS present_late_count,
    COUNT(DISTINCT(IIF(present_type = 'Early Present', vsync, NULL))) AS present_early_count,
    COUNT(DISTINCT(IIF(present_type = 'Dropped Frame', vsync, NULL))) AS present_dropped_count,
    COUNT(DISTINCT(IIF(present_type = 'Unknown Present', vsync, NULL))) AS present_unknown_count
  FROM splitted_jank_type_timeline
  GROUP BY upid, jank_type
)
SELECT
  AndroidFrameTimelineMetric(
    'total_frames', SUM(total_frames),
    'missed_app_frames', SUM(missed_app_frames),
    'dropped_frames', SUM(dropped_frames),
    'jank_breakdown', (
      SELECT
        AndroidFrameTimelineMetric_AppJankBreakdown(
          'jank_start_latency_ms_avg', AVG(jank_start_latency)
          , 'jank_cpu_draw_ms_avg', AVG(jank_cpu_draw_dur)
          , 'jank_gpu_draw_ms_avg', AVG(jank_gpu_draw_dur)
          , 'jank_total_draw_ms_avg', AVG(jank_total_draw_dur)
          , 'jank_overtime_ms_avg', AVG(jank_overtime_dur)
          , 'jank_missed_vsync_avg', AVG(jank_missed_vsync)
          , 'jank_missed_vsync_max', MAX(jank_missed_vsync)
        )
      FROM app_jank_breakdown
    ),
    'process', (
      SELECT
        RepeatedField(
          AndroidFrameTimelineMetric_ProcessBreakdown(
            'process', process_metadata,
            'total_frames', total_frames,
            'missed_frames', missed_frames,
            'missed_app_frames', missed_app_frames,
            'missed_sf_frames', missed_sf_frames,
            'frame_dur_max', frame_dur_max,
            'frame_dur_avg', frame_dur_avg,
            'frame_dur_p50', frame_dur_p50,
            'frame_dur_p90', frame_dur_p90,
            'frame_dur_p95', frame_dur_p95,
            'frame_dur_p99', frame_dur_p99,
            'frame_dur_ms_p50', frame_dur_ms_p50,
            'frame_dur_ms_p90', frame_dur_ms_p90,
            'frame_dur_ms_p95', frame_dur_ms_p95,
            'frame_dur_ms_p99', frame_dur_ms_p99,
            'dropped_frames', dropped_frames,
            'jank_breakdown', (
              SELECT
                AndroidFrameTimelineMetric_AppJankBreakdown(
                  'jank_start_latency_ms_avg', AVG(jank_start_latency)
                  , 'jank_cpu_draw_ms_avg', AVG(jank_cpu_draw_dur)
                  , 'jank_gpu_draw_ms_avg', AVG(jank_gpu_draw_dur)
                  , 'jank_total_draw_ms_avg', AVG(jank_total_draw_dur)
                  , 'jank_overtime_ms_avg', AVG(jank_overtime_dur)
                  , 'jank_missed_vsync_avg', AVG(jank_missed_vsync)
                  , 'jank_missed_vsync_max', MAX(jank_missed_vsync)
                )
              FROM app_jank_breakdown
              WHERE upid = process.upid
            ),
            'jank_types', (
              SELECT
                RepeatedField(
                  AndroidFrameTimelineMetric_JankTypeMetric(
                    'type', jank_type,
                    'total_count', total_count,
                    'present_unspecified_count', present_unspecified_count,
                    'present_on_time_count', present_on_time_count,
                    'present_late_count', present_late_count,
                    'present_early_count', present_early_count,
                    'present_dropped_count', present_dropped_count,
                    'present_unknown_count', present_unknown_count
                  )
                )
              FROM per_process_jank_type_metric
              WHERE upid = process.upid
            )
          )
        )
      FROM android_frame_timeline_metric_per_process process
    ),
    'jank_types', (
      SELECT
        RepeatedField(
          AndroidFrameTimelineMetric_JankTypeMetric(
            'type', jank_type,
            'total_count', total_count,
            'present_unspecified_count', present_unspecified_count,
            'present_on_time_count', present_on_time_count,
            'present_late_count', present_late_count,
            'present_early_count', present_early_count,
            'present_dropped_count', present_dropped_count,
            'present_unknown_count', present_unknown_count
          )
        )
      FROM per_jank_type_metric
    )
  )
FROM android_frame_timeline_metric_per_process
JOIN app_jank_breakdown USING (upid);
