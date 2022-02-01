-- Isolate the SurfaceFlinger process Id
DROP TABLE IF EXISTS android_sysui_cuj_sf_process;
CREATE TABLE android_sysui_cuj_sf_process AS
SELECT name, upid FROM process
WHERE process.name='/system/bin/surfaceflinger'
LIMIT 1;

DROP VIEW IF EXISTS surfaceflinger_track;
CREATE VIEW surfaceflinger_track AS
SELECT tr.id AS track_id, t.utid, t.tid
FROM process p JOIN thread t ON p.upid = t.upid
     JOIN thread_track tr ON tr.utid = t.utid
WHERE p.name='/system/bin/surfaceflinger';

DROP VIEW IF EXISTS sf_actual_frame_timeline_slice;
CREATE VIEW sf_actual_frame_timeline_slice AS
SELECT actual.* FROM actual_frame_timeline_slice actual JOIN android_sysui_cuj_sf_process USING (upid);

DROP VIEW IF EXISTS android_sysui_cuj_surfaceflinger_main_thread;
CREATE VIEW android_sysui_cuj_surfaceflinger_main_thread AS
  SELECT android_sysui_cuj_sf_process.name as process_name, thread.utid
  FROM thread JOIN android_sysui_cuj_sf_process USING (upid)
  WHERE thread.is_main_thread;

DROP TABLE IF EXISTS android_sysui_cuj_surfaceflinger_main_thread_slices;
CREATE TABLE android_sysui_cuj_surfaceflinger_main_thread_slices AS
  SELECT
    process_name,
    thread.utid,
    slice.*,
    ts + dur AS ts_end
  FROM slice
  JOIN thread_track ON slice.track_id = thread_track.id
  JOIN android_sysui_cuj_surfaceflinger_main_thread thread USING (utid)
  WHERE dur > 0;

DROP VIEW IF EXISTS android_sysui_cuj_surfaceflinger_gpu_completion_thread;
CREATE VIEW android_sysui_cuj_surfaceflinger_gpu_completion_thread AS
  SELECT android_sysui_cuj_sf_process.name as process_name, thread.utid
  FROM thread JOIN android_sysui_cuj_sf_process USING (upid)
  WHERE thread.name = 'GPU completion';

DROP VIEW IF EXISTS android_sysui_cuj_surfaceflinger_renderengine_thread;
CREATE VIEW android_sysui_cuj_surfaceflinger_renderengine_thread AS
  SELECT android_sysui_cuj_sf_process.name as process_name, thread.utid
  FROM thread JOIN android_sysui_cuj_sf_process USING (upid)
  WHERE thread.name = 'RenderEngine';

DROP TABLE IF EXISTS android_sysui_cuj_surfaceflinger_renderengine_slices;
CREATE TABLE android_sysui_cuj_surfaceflinger_renderengine_slices AS
  SELECT
    process_name,
    thread.utid,
    slice.*,
    ts + dur AS ts_end
  FROM slice
  JOIN thread_track ON slice.track_id = thread_track.id
  JOIN android_sysui_cuj_surfaceflinger_renderengine_thread thread USING (utid)
  WHERE dur > 0;

DROP VIEW IF EXISTS android_sysui_cuj_surfaceflinger_gpu_completion_slices;
CREATE VIEW android_sysui_cuj_surfaceflinger_gpu_completion_slices AS
  SELECT
    process_name,
    thread.utid,
    slice.*,
    ts + dur AS ts_end,
    -- Extracts 1234 from 'waiting for GPU completion 1234'
    CAST(STR_SPLIT(slice.name, ' ', 4) AS INTEGER) as idx
  FROM slice
  JOIN thread_track ON slice.track_id = thread_track.id
  JOIN android_sysui_cuj_surfaceflinger_gpu_completion_thread thread USING (utid)
  WHERE slice.name GLOB 'waiting for GPU completion *'
  AND dur > 0;

DROP VIEW IF EXISTS android_sysui_cuj_surfaceflinger_on_message_invalidate_slices;
CREATE VIEW android_sysui_cuj_surfaceflinger_on_message_invalidate_slices AS
  SELECT
    slices.*,
    -- Extract the vsync number from name like 'onMessageInvalidate 235991 vsyncIn 15.992ms'
    CAST(STR_SPLIT(slices.name, ' ', 1) AS INTEGER) as vsync,
    lag(slices.ts_end) OVER (ORDER BY slices.ts_end ASC) AS ts_prev_frame_end,
    lead(slices.ts) OVER (ORDER BY slices.ts ASC) AS ts_next_frame_start
  FROM android_sysui_cuj_surfaceflinger_main_thread_slices slices
  JOIN sf_actual_frame_timeline_slice fte
-- In rare cases there is a clock drift after device suspends
-- This may cause the actual/expected timeline to be misaligned with the rest
-- of the trace for a short period.
-- Do not use the timelines if it seems that this happened.
  ON vsync == fte.name AND slices.ts >= fte.ts AND slices.ts <= fte.ts + fte.dur
  WHERE slices.name GLOB 'onMessageInvalidate *';

DROP VIEW IF EXISTS android_sysui_cuj_surfaceflinger_main_thread_frames;
CREATE VIEW android_sysui_cuj_surfaceflinger_main_thread_frames AS
  WITH commit_to_composite AS (
    SELECT
      commits.ts AS commit_ts,
      commits.name AS name,
      min(composite.ts) AS composite_ts
      FROM android_sysui_cuj_surfaceflinger_main_thread_slices commits
      JOIN android_sysui_cuj_surfaceflinger_main_thread_slices composite ON composite.ts > commits.ts_end
      WHERE composite.name = "composite"
      AND commits.name GLOB "commit *"
      GROUP BY commits.ts
  )
  SELECT
    CAST(STR_SPLIT(match.name, ' ', 1) AS INTEGER) AS vsync,
    match.commit_ts AS ts,
    composite.ts_end AS ts_end,
    composite.ts_end - match.commit_ts AS dur,
    lag(composite.ts_end) OVER (ORDER BY composite.ts_end ASC) AS ts_prev_frame_end,
    lead(match.commit_ts) OVER (ORDER BY match.commit_ts ASC) AS ts_next_frame_start
  FROM commit_to_composite match
  JOIN android_sysui_cuj_surfaceflinger_main_thread_slices composite ON match.composite_ts = composite.ts
  WHERE composite.name = "composite";

-- Find SurfaceFlinger Slices
DROP TABLE IF EXISTS surfaceflinger_slices;
CREATE TABLE surfaceflinger_slices AS
SELECT slice.* FROM slice
JOIN surfaceflinger_track sf ON slice.track_id = sf.track_id;

-- Calculate last_cuj table if not already present (avoid a dependency on android_sysui_cuj.sql)
DROP TABLE IF EXISTS android_sysui_cuj_last_cuj;
CREATE TABLE android_sysui_cuj_last_cuj AS
  SELECT
    process.name AS name,
    process.upid AS upid,
    process_metadata.metadata AS process_metadata,
    SUBSTR(slice.name, 3, LENGTH(slice.name) - 3) AS cuj_name,
    ts AS ts_start,
    ts + dur AS ts_end,
    dur AS dur
  FROM slice
  JOIN process_track ON slice.track_id = process_track.id
  JOIN process USING (upid)
  JOIN process_metadata USING (upid)
  WHERE
    slice.name GLOB 'J<*>'
    AND slice.dur > 0
    AND (
      process.name GLOB 'com.google.android*'
      OR process.name GLOB 'com.android.*')
  ORDER BY ts desc
  LIMIT 1;

-- Find flows between actual frame slices from app process to surfaceflinger, allowing us to
-- correlate vsyncs.
DROP TABLE IF EXISTS android_sysui_cuj_surfaceflinger_app_flow_vsyncs;
CREATE TABLE android_sysui_cuj_surfaceflinger_app_flow_vsyncs AS
SELECT s1.name AS app_vsync, s1.id AS app_slice_id, cuj_process.name AS app_process, s2.name AS sf_vsync, s2.id as sf_slice_id
FROM actual_frame_timeline_slice slice
JOIN directly_connected_flow(slice.id) flow
JOIN actual_frame_timeline_slice s1 ON slice_in == s1.id
JOIN sf_actual_frame_timeline_slice s2 ON slice_out == s2.id
JOIN android_sysui_cuj_last_cuj cuj_process ON s1.upid = cuj_process.upid
GROUP BY app_vsync, sf_vsync;

-- Filter to those SF frames which flow from app frames that are within the app vsync boundaries of
-- the CUJ
DROP TABLE IF EXISTS android_sysui_cuj_sf_frames_in_cuj;
CREATE TABLE android_sysui_cuj_sf_frames_in_cuj AS
SELECT
  slice.ts,
  slice.dur,
  slice.jank_type,
  slice.ts + slice.dur AS ts_end,
  flows.sf_vsync,
  flows.app_vsync
FROM android_sysui_cuj_frame_timeline_events app_frames
JOIN android_sysui_cuj_surfaceflinger_app_flow_vsyncs flows ON app_frames.vsync == flows.app_vsync
JOIN actual_frame_timeline_slice slice ON slice.name = flows.sf_vsync
GROUP BY flows.sf_vsync;

-- Take the min and max vsync to define the SurfaceFlinger boundaries
DROP TABLE IF EXISTS android_sysui_cuj_sf_vsync_boundaries;
CREATE TABLE android_sysui_cuj_sf_vsync_boundaries AS
SELECT MIN(sf_vsync) as vsync_min, MAX(sf_vsync) as vsync_max
FROM android_sysui_cuj_sf_frames_in_cuj;

-- Define the start and end timestamps of the CUJ relative to SurfaceFlinger
DROP TABLE IF EXISTS android_sysui_cuj_sf_ts_boundaries;
CREATE TABLE android_sysui_cuj_sf_ts_boundaries AS
SELECT ts, ts_end - ts as dur, ts_end FROM
(SELECT
(SELECT ts FROM android_sysui_cuj_sf_frames_in_cuj ORDER BY ts ASC LIMIT 1) as ts,
(SELECT ts_end FROM android_sysui_cuj_sf_frames_in_cuj ORDER BY ts_end DESC LIMIT 1) as ts_end);

-- Find SurfaceFlinger GPU completions that are within the CUJ
DROP TABLE IF EXISTS android_sysui_cuj_surfaceflinger_gpu_completion_slices_in_cuj;
CREATE TABLE android_sysui_cuj_surfaceflinger_gpu_completion_slices_in_cuj AS
SELECT slices.* FROM android_sysui_cuj_surfaceflinger_gpu_completion_slices slices
JOIN android_sysui_cuj_sf_ts_boundaries cuj_boundaries
ON slices.ts >= cuj_boundaries.ts AND slices.ts <= cuj_boundaries.ts_end;

DROP TABLE IF EXISTS android_sysui_cuj_gcs_to_mt_match;
CREATE TABLE android_sysui_cuj_gcs_to_mt_match AS
-- Match Mainthread slice with the first GPU Completion that begins during it
SELECT
gcs.ts as gcs_ts,
gcs.ts_end as gcs_ts_end,
gcs.dur as gcs_dur,
gcs.idx as idx,
mtf.ts as mts_ts,
mtf.vsync as vsync
FROM android_sysui_cuj_surfaceflinger_gpu_completion_slices_in_cuj gcs
-- join with all previous render frames but take latest start time
JOIN android_sysui_cuj_surfaceflinger_main_thread_frames mtf ON gcs.ts > mtf.ts AND gcs.ts < mtf.ts + mtf.dur
GROUP BY gcs.ts, gcs.ts_end, gcs.dur, gcs.idx;

-- Those SurfaceFlinger Frames where we missed the deadline
DROP TABLE IF EXISTS android_sysui_cuj_sf_missed_frames;
CREATE TABLE android_sysui_cuj_sf_missed_frames AS
SELECT
  ROW_NUMBER() OVER (ORDER BY frame.ts) AS frame_number,
  frame.sf_vsync AS vsync,
  frame.ts AS ts_unadjusted,
  frame.dur AS dur_unadjusted,
  (frame.ts + frame.dur) AS ts_end_unadjusted,
  max(mtf.ts_prev_frame_end, frame.ts) AS ts,
  min(mtf.ts_next_frame_start, frame.ts_end) AS ts_end,
  min(mtf.ts_next_frame_start, frame.ts_end) - max(mtf.ts_prev_frame_end, frame.ts) AS dur,
  gcs.gcs_ts,
  gcs.gcs_ts_end,
  gcs.gcs_dur
FROM android_sysui_cuj_sf_frames_in_cuj frame
JOIN android_sysui_cuj_surfaceflinger_main_thread_frames mtf ON frame.sf_vsync = mtf.vsync
JOIN android_sysui_cuj_gcs_to_mt_match gcs ON gcs.vsync = frame.sf_vsync
WHERE frame.jank_type != 'None';
