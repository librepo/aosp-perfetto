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

-- Create the base table (`android_jank_cuj`) containing all completed CUJs
-- found in the trace.
-- This script will use the `android_jank_cuj_main_thread_frame_boundary`,
-- containing bounds of frames within jank CUJs.
SELECT RUN_METRIC('android/android_jank_cuj.sql');

INCLUDE PERFETTO MODULE android.slices;
INCLUDE PERFETTO MODULE android.binder;
INCLUDE PERFETTO MODULE android.critical_blocking_calls;
INCLUDE PERFETTO MODULE android.frames.timeline;

DROP TABLE IF EXISTS android_cujs;
CREATE TABLE android_cujs AS
    SELECT
        cuj_id,
        cuj.upid,
        t.utid as ui_thread,
        process_name,
        process_metadata,
        cuj_name,
        cuj.layer_id,
        tb.ts,
        tb.dur,
        tb.ts_end,
        COALESCE(begin_vsync, -1) as begin_vsync,
        COALESCE(end_vsync, -1) as end_vsync
    FROM android_jank_cuj_main_thread_cuj_boundary tb
        JOIN android_jank_cuj cuj USING (cuj_id)
        JOIN android_jank_cuj_main_thread t USING (cuj_id);


-- While calculating the metric, there are two possibilities for a blocking call:
-- 1. Blocking call is completely within a frame boundary.
-- 2. Blocking call crosses the frame boundary into the next frame.
-- For the first case, the blocking call duration is the 'dur' field value itself. But for the
-- second case, the calculation needs to be made such that the blocking call is attributed to both
-- frames, and the blocking call duration is split between the two frames.
DROP TABLE IF EXISTS blocking_calls_per_frame;
CREATE TABLE blocking_calls_per_frame AS
WITH blocking_calls AS (
  SELECT *,
  (ts + dur) as ts_end
  FROM _android_critical_blocking_calls
),
frames AS (SELECT *, (ts + dur) as ts_end FROM android_layer_frames)
SELECT MIN(a.dur,
       b.ts_end - a.ts,
       a.ts_end - b.ts) as dur,
       CASE
        -- Considering cases where blocking call overlaps with two frames.
        WHEN (a.ts_end <= b.ts_end AND a.ts >= b.ts) THEN a.ts
        WHEN (a.ts_end > b.ts_end AND a.ts >= b.ts) THEN a.ts
        WHEN (a.ts_end <= b.ts_end AND a.ts < b.ts) THEN b.ts
        ELSE a.ts
       END as ts,
       a.upid,
       a.name,
       a.process_name,
       a.utid,
       b.frame_id,
       b.layer_id
          FROM blocking_calls a JOIN frames b
  ON a.upid = b.upid AND a.utid = b.utid
   -- The following condition to accommodate blocking call crossing frame boundary. The blocking
   -- call starts in a frame and ends in a frame. It can either be the same frame or a different
   -- frame.
  WHERE (a.ts >= b.ts
       AND a.ts <= b.ts_end)
  OR (a.ts_end >= b.ts
       AND a.ts_end <= b.ts_end);

-- Table capturing the full and partial frames within a CUJ boundary. This table captures the
-- layer ID associated with the actual frame too.
DROP TABLE IF EXISTS frames_in_cuj;
CREATE TABLE frames_in_cuj AS
WITH frames AS (SELECT *, (ts + dur) as ts_end FROM android_layer_frames)
SELECT b.cuj_name,
       b.upid,
       b.process_name,
       a.layer_id,
       a.frame_id,
       b.cuj_id,
       CASE
        -- Edge cases at the beginning and end of the CUJ.
        WHEN (a.ts_end <= b.ts_end AND a.ts_end >= b.ts) THEN MAX(a.ts, b.ts)
        WHEN (a.ts_end > b.ts_end) THEN a.ts
        ELSE a.ts
       END as ts,
       MIN(a.dur,
       b.ts_end - a.ts,
       a.ts_end - b.ts) as dur
       FROM
frames a JOIN android_cujs b
ON a.upid = b.upid AND a.layer_id = b.layer_id AND a.utid = b.ui_thread
WHERE frame_id >= begin_vsync AND frame_id <= end_vsync AND
      ((a.ts >= b.ts
      AND a.ts <= b.ts_end)
      OR
      (a.ts_end >= b.ts
      AND a.ts_end <= b.ts_end));

-- Combine the above two tables to get blocking calls within frame within CUJ.
DROP TABLE IF EXISTS blocking_calls_frame_cuj;
CREATE TABLE blocking_calls_frame_cuj AS
SELECT b.upid,
  b.frame_id,
  b.layer_id,
  b.name,
  a.cuj_name,
  b.ts,
  b.dur,
  b.process_name
FROM frames_in_cuj a JOIN blocking_calls_per_frame b USING (upid, frame_id, layer_id) WHERE (b.ts + b.dur) <= (a.ts + a.dur);

-- Calculate the mean/max values for duration and count for blocking calls per frame.
DROP TABLE IF EXISTS android_blocking_calls_cuj_per_frame_calls;
CREATE TABLE android_blocking_calls_cuj_per_frame_calls AS
WITH blocking_calls_aggregate_values AS (
  -- Aggregate the count and sum for each blocking call by grouping on CUJ name, blocking
  -- call name and frame ID(vsync).
  SELECT CAST(COUNT(*) AS FLOAT) as cnt, SUM(dur) as total_dur, MAX(dur) as max_dur_ns, cuj_name, upid, process_name, name
  FROM blocking_calls_frame_cuj
  group by cuj_name, name, frame_id
),
frame_cnt_per_cuj AS (
  -- Calculate the total number of frames for all CUJs across all instances(eg. multiple
  -- instances for the same CUJ).
  SELECT COUNT(*) as frame_cnt, cuj_name FROM frames_in_cuj GROUP BY cuj_name
)
SELECT
    CAST(SUM(cnt)/frame_cnt AS FLOAT) as mean_cnt,
    MAX(cnt) as max_cnt,
    SUM(total_dur)/frame_cnt as mean_dur_ns,
    MAX(max_dur_ns) as max_dur_ns,
    name,
    upid,
    a.cuj_name,
    process_name
FROM blocking_calls_aggregate_values a JOIN frame_cnt_per_cuj b
ON a.cuj_name = b.cuj_name
group by a.cuj_name, name;

DROP VIEW IF EXISTS android_blocking_calls_cuj_per_frame_metric_output;
CREATE PERFETTO VIEW android_blocking_calls_cuj_per_frame_metric_output AS
SELECT AndroidBlockingCallsCujPerFrameMetric('cuj', (
    SELECT RepeatedField(
        AndroidBlockingCallsCujPerFrameMetric_Cuj(
            'name', cuj_name,
            'process', process_metadata,
            'blocking_calls', (
                SELECT RepeatedField(
                    AndroidBlockingCallPerFrame(
                        'name', b.name,
                        'max_dur_ms', CAST(max_dur_ns / 1e6 AS FLOAT),
                        'max_dur_ns', b.max_dur_ns,
                        'mean_dur_ms', CAST(mean_dur_ns / 1e6 AS FLOAT),
                        'mean_dur_ns', CAST(b.mean_dur_ns AS INT),
                        'max_cnt', b.max_cnt,
                        'mean_cnt', CAST(b.mean_cnt AS FLOAT)
                    )
                )
                FROM android_blocking_calls_cuj_per_frame_calls b
                WHERE b.cuj_name = cuj.cuj_name and b.upid = cuj.upid
                GROUP BY b.cuj_name
            )
        )
    )
    FROM (SELECT * FROM android_cujs group by cuj_name) cuj
));
