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

-- Extract all jank CUJs. Latency CUJs are not considered for this metric.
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

-- We have:
--  (1) a list of slices from the main thread of each process from the
--  all_main_thread_relevant_slices table.
--  (2) a list of android cuj with beginning, end, and process
-- It's needed to:
--  (1) assign a cuj to each slice. If there are multiple cujs going on during a
--      slice, there needs to be 2 entries for that slice, one for each cuj id.
--  (2) each slice needs to be trimmed to be fully inside the cuj associated
--      (as we don't care about what's outside cujs)
DROP TABLE IF EXISTS main_thread_slices_scoped_to_cujs;
CREATE PERFETTO TABLE main_thread_slices_scoped_to_cujs AS
SELECT
    s.id,
    s.id AS slice_id,
    s.name,
    max(s.ts, cuj.ts) AS ts,
    min(s.ts + s.dur, cuj.ts_end) as ts_end,
    min(s.ts + s.dur, cuj.ts_end) - max(s.ts, cuj.ts) AS dur,
    cuj.cuj_id,
    cuj.cuj_name,
    s.process_name,
    s.upid,
    s.utid
FROM _android_critical_blocking_calls s
    JOIN  android_cujs cuj
    -- only when there is an overlap
    ON s.ts + s.dur > cuj.ts AND s.ts < cuj.ts_end
        -- and are from the same process
        AND s.upid = cuj.upid
        -- from the CUJ ui thread only
        AND s.utid = cuj.ui_thread;

-- Associate each blocking call within a CUJ to a specific frame.
DROP TABLE IF EXISTS blocking_calls_cuj_frame_boundary;
CREATE PERFETTO TABLE blocking_calls_cuj_frame_boundary AS
-- Extract the layerId from the actual frame timeline. This is needed to differentiate blocking\
-- calls on CUJs in case of overlapping CUJs(multiple layers).
WITH actual_timeline AS (
  SELECT ts, dur, CAST(STR_SPLIT(layer_name, '#', 1) AS INTEGER) AS layer_id, CAST(name AS INTEGER) AS vsync
  FROM actual_frame_timeline_slice
  WHERE dur > 0
),
-- Extract the actual frame timeline slices that fall within the CUJ boundary. This step is done
-- to get the end timestamp of the actual frame, which will be used later as a boundary for the
-- blocking calls. Frames whose vsync ID falls between the begin and end vsync of the CUJ are
-- selected.
relevant_timeline_slices AS (
  SELECT vsync, actual_timeline.ts, android_cujs.ts, (actual_timeline.ts + actual_timeline.dur) as ts_frame_end, actual_timeline.layer_id, cuj_name
  FROM actual_timeline RIGHT JOIN android_cujs
  ON actual_timeline.layer_id = android_cujs.layer_id
  WHERE vsync >= begin_vsync AND vsync <= end_vsync
)
-- While calculating the metric, there are two possibilities for a blocking call:
-- 1. Blocking call is completely within a frame boundary.
-- 2. Blocking call crosses the frame boundary into the next frame.
-- For the first case, the blocking call duration is the 'dur' field value itself. But for the
-- second case, the calculation needs to be made such that the blocking call is attributed to both
-- frames, and the blocking call duration is split between the two frames. This column is named as
-- dur_in_frame.
SELECT blocking_calls_cuj.*,
       MAX(a.ts_frame_end, cuj_frame_boundary.ts_end) as ts_end_actual,
       MIN(blocking_calls_cuj.dur,
           MAX(a.ts_frame_end, cuj_frame_boundary.ts_end) - blocking_calls_cuj.ts,
           blocking_calls_cuj.ts_end - MAX(blocking_calls_cuj.ts, cuj_frame_boundary.ts)) as dur_in_frame,
       a.vsync
FROM android_cujs cujs
   JOIN android_jank_cuj_main_thread_frame_boundary cuj_frame_boundary
   ON cujs.cuj_id = cuj_frame_boundary.cuj_id
   JOIN main_thread_slices_scoped_to_cujs blocking_calls_cuj
   -- join on cuj_name, as we want metrics aggregated by CUJ name, and not by cuj ID.
   ON cujs.cuj_name = blocking_calls_cuj.cuj_name
   JOIN relevant_timeline_slices a
   -- join on vsync ID and layer ID specific to the CUJ.
   ON a.vsync = cuj_frame_boundary.vsync AND a.layer_id = cujs.layer_id
   -- The following condition to accommodate blocking call crossing frame boundary. The blocking
   -- call starts in a frame and ends in a frame. It can either be the same frame or a different
   -- frame.
   WHERE (blocking_calls_cuj.ts >= cuj_frame_boundary.ts
          AND blocking_calls_cuj.ts <= ts_end_actual)
   OR (blocking_calls_cuj.ts_end >= cuj_frame_boundary.ts
       AND blocking_calls_cuj.ts_end <= ts_end_actual)
   ORDER BY blocking_calls_cuj.ts;

-- Calculate the mean/max values for duration and count for blocking calls per frame.
DROP TABLE IF EXISTS android_blocking_calls_cuj_per_frame_calls;
CREATE TABLE android_blocking_calls_cuj_per_frame_calls AS
SELECT
    CAST(SUM(cnt)/frame_cnt AS FLOAT) as mean_cnt,
    MAX(cnt) as max_cnt,
    SUM(total_dur)/frame_cnt as mean_dur_ns,
    MAX(max_dur_ns) as max_dur_ns,
    name,
    upid,
    a.cuj_name,
    process_name
    FROM
      (
        -- Aggregate the count and sum for each blocking call by grouping on CUJ name, blocking call name vsync ID.
        SELECT CAST(COUNT(*) AS FLOAT) as cnt, SUM(dur_in_frame) as total_dur, MAX(dur_in_frame) as max_dur_ns, cuj_name, upid, process_name, name
        FROM blocking_calls_cuj_frame_boundary
        group by cuj_name, name, vsync
      ) a JOIN
      (
        -- Calculate the total number of frames for all CUJs across all instances(eg. multiple
        -- instances for the same CUJ).
        SELECT COUNT(*) as frame_cnt, cuj_name FROM android_jank_cuj_main_thread_frame_boundary a JOIN android_jank_cuj c ON a.cuj_id = c.cuj_id GROUP BY cuj_name
      ) b
      ON a.cuj_name = b.cuj_name
  group by a.cuj_name, name;

DROP VIEW IF EXISTS android_blocking_calls_cuj_per_frame_metric_output;
CREATE PERFETTO VIEW android_blocking_calls_cuj_per_frame_metric_output AS
SELECT AndroidBlockingCallsCujPerFrameMetric('cuj', (
    SELECT RepeatedField(
        AndroidBlockingCallsCujPerFrameMetric_Cuj(
            'name', cuj_name,
            'process', process_metadata,
            'begin_vsync', begin_vsync,
            'end_vsync', end_vsync,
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
