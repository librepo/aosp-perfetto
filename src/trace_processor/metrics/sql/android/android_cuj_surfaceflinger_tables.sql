-- Isolate the SurfaceFlinger process Id
DROP TABLE IF EXISTS sf_process;
CREATE TABLE sf_process AS
SELECT name, upid FROM process
WHERE process.cmdline='/system/bin/surfaceflinger'
LIMIT 1;

DROP TABLE IF EXISTS sf_actual_frame_timeline_slice;
CREATE TABLE sf_actual_frame_timeline_slice AS
SELECT actual.* FROM actual_frame_timeline_slice actual JOIN sf_process USING (upid);

SELECT RUN_METRIC(
  'android/android_hwui_threads.sql',
  'table_name_prefix', 'android_cuj_surfaceflinger',
  'process_allowlist_table', 'sf_process');

DROP VIEW IF EXISTS surfaceflinger_on_message_invalidate_slices;
CREATE VIEW surfaceflinger_on_message_invalidate_slices AS
  SELECT
    slices.*,
    -- Extract the vsync number from name like 'onMessageInvalidate 235991 vsyncIn 15.992ms'
    CAST(STR_SPLIT(slices.name, ' ', 1) AS INTEGER) as vsync,
    lag(slices.ts_end) OVER (ORDER BY slices.ts_end ASC) AS ts_prev_frame_end,
    lead(slices.ts) OVER (ORDER BY slices.ts ASC) AS ts_next_frame_start
  FROM android_cuj_surfaceflinger_main_thread_slices slices
  JOIN sf_actual_frame_timeline_slice fte
-- In rare cases there is a clock drift after device suspends
-- This may cause the actual/expected timeline to be misaligned with the rest
-- of the trace for a short period.
-- Do not use the timelines if it seems that this happened.
  ON vsync == fte.name AND slices.ts >= fte.ts AND slices.ts <= fte.ts + fte.dur
  WHERE slices.name GLOB 'onMessageInvalidate *';

-- Find SurfaceFlinger Slices
DROP TABLE IF EXISTS surfaceflinger_slices;
CREATE TABLE surfaceflinger_slices AS
SELECT slice.* FROM slice
JOIN surfaceflinger_track sf ON slice.track_id = sf.track_id;

-- Find flows between actual frame slices from app process to surfaceflinger, allowing us to
-- correlate vsyncs.
DROP TABLE IF EXISTS surfaceflinger_app_flow_vsyncs;
CREATE TABLE surfaceflinger_app_flow_vsyncs AS
SELECT s1.name AS app_vsync, s1.id AS app_slice_id, cuj_process.name AS app_process, s2.name AS sf_vsync, s2.id as sf_slice_id
FROM actual_frame_timeline_slice slice
JOIN directly_connected_flow(slice.id) flow
JOIN actual_frame_timeline_slice s1 ON slice_in == s1.id
JOIN actual_frame_timeline_slice s2 ON slice_out == s2.id
JOIN android_sysui_cuj_last_cuj cuj_process ON s1.upid = cuj_process.upid
JOIN sf_process sf on s2.upid == sf.upid
GROUP BY app_vsync, sf_vsync;

-- Filter to those SF frames which flow from app frames that are within the app vsync boundaries of
-- the CUJ
DROP TABLE IF EXISTS android_cuj_sf_frames_in_cuj;
CREATE TABLE android_cuj_sf_frames_in_cuj AS
SELECT
  slice.ts,
  slice.dur,
  slice.jank_type,
  slice.ts + slice.dur AS ts_end,
  flows.sf_vsync,
  flows.app_vsync
FROM android_sysui_cuj_frame_timeline_events app_frames
JOIN surfaceflinger_app_flow_vsyncs flows ON app_frames.vsync == flows.app_vsync
JOIN actual_frame_timeline_slice slice ON slice.name = flows.sf_vsync
GROUP BY flows.sf_vsync;

-- Take the min and max vsync to define the SurfaceFlinger boundaries
DROP TABLE IF EXISTS android_cuj_sf_vsync_boundaries;
CREATE TABLE android_cuj_sf_vsync_boundaries AS
SELECT MIN(sf_vsync) as vsync_min, MAX(sf_vsync) as vsync_max
FROM android_cuj_sf_frames_in_cuj;

-- Define the start and end timestamps of the CUJ relative to SurfaceFlinger
DROP TABLE IF EXISTS android_cuj_sf_ts_boundaries;
CREATE TABLE android_cuj_sf_ts_boundaries AS
SELECT ts, ts_end - ts as dur, ts_end FROM
(SELECT
(SELECT ts FROM android_cuj_sf_frames_in_cuj ORDER BY ts ASC LIMIT 1) as ts,
(SELECT ts_end FROM android_cuj_sf_frames_in_cuj ORDER BY ts_end DESC LIMIT 1) as ts_end);

-- Find SurfaceFlinger GPU completions that are within the CUJ
DROP TABLE IF EXISTS android_cuj_surfaceflinger_gpu_completion_slices_in_cuj;
CREATE TABLE android_cuj_surfaceflinger_gpu_completion_slices_in_cuj AS
SELECT slices.* FROM android_cuj_surfaceflinger_gpu_completion_slices slices
JOIN android_cuj_sf_ts_boundaries cuj_boundaries
ON slices.ts >= cuj_boundaries.ts AND slices.ts <= cuj_boundaries.ts_end;

DROP TABLE IF EXISTS gcs_to_mt_match;
CREATE TABLE gcs_to_mt_match AS
-- Match Mainthread slice with the first GPU Completion that begins during it
SELECT
gcs.ts as gcs_ts,
gcs.ts_end as gcs_ts_end,
gcs.dur as gcs_dur,
gcs.idx as idx,
mts.ts as mts_ts,
mts.vsync as vsync
FROM android_cuj_surfaceflinger_gpu_completion_slices_in_cuj gcs
-- join with all previous render frames but take latest start time
JOIN surfaceflinger_on_message_invalidate_slices mts ON gcs.ts > mts.ts AND gcs.ts < mts.ts + mts.dur
GROUP BY gcs.ts, gcs.ts_end, gcs.dur, gcs.idx;

-- Those SurfaceFlinger Frames where we missed the deadline
DROP TABLE IF EXISTS android_cuj_sf_missed_frames;
CREATE TABLE android_cuj_sf_missed_frames AS
SELECT
  ROW_NUMBER() OVER (ORDER BY frame.ts) AS frame_number,
  frame.sf_vsync AS vsync,
  frame.ts AS ts_unadjusted,
  frame.dur AS dur_unadjusted,
  (frame.ts + frame.dur) AS ts_end_unadjusted,
  max(slice.ts_prev_frame_end, frame.ts) AS ts,
  min(slice.ts_next_frame_start, frame.ts_end) AS ts_end,
  min(slice.ts_next_frame_start, frame.ts_end) - max(slice.ts_prev_frame_end, frame.ts) AS dur,
  gcs.gcs_ts,
  gcs.gcs_ts_end,
  gcs.gcs_dur
FROM android_cuj_sf_frames_in_cuj frame
JOIN surfaceflinger_on_message_invalidate_slices slice ON frame.sf_vsync = slice.vsync
JOIN gcs_to_mt_match gcs ON gcs.vsync = frame.sf_vsync
WHERE frame.jank_type != 'None';
