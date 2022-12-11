--
-- Copyright 2019 The Android Open Source Project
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

-- Define process metadata functions.
SELECT RUN_METRIC('android/process_metadata.sql');
SELECT IMPORT('android.process_metadata');

SELECT IMPORT('common.slices');
SELECT IMPORT('android.startup.launches');

-- The start of the launching event corresponds to the end of the AM handling
-- the startActivity intent, whereas the end corresponds to the first frame drawn.
-- Only successful app launches have a launching event.
DROP TABLE IF EXISTS launching_events;
CREATE TABLE launching_events AS
SELECT * FROM android_launching_events;

-- All activity launches in the trace, keyed by ID.
-- Populated by different scripts depending on the platform version / contents.
-- See android/startup/launches*.sql
DROP TABLE IF EXISTS launches;
CREATE TABLE launches AS
SELECT * FROM android_launches
;
-- Create a table containing only the slices which are necessary for determining
-- whether a launch happened
DROP TABLE IF EXISTS launch_indicator_slices;
CREATE TABLE launch_indicator_slices AS
SELECT ts, name, track_id
FROM slice
WHERE name IN ('bindApplication', 'activityStart', 'activityResume');

SELECT CREATE_FUNCTION(
  'LAUNCH_INDICATOR_SLICE_COUNT(start_ts LONG, end_ts LONG, utid INT, name STRING)',
  'INT',
  '
    SELECT COUNT(1)
    FROM thread_track t
    JOIN launch_indicator_slices s ON s.track_id = t.id
    WHERE
      t.utid = $utid AND
      s.ts >= $start_ts AND
      s.ts < $end_ts AND
      s.name = $name
  '
);

-- Maps a launch to the corresponding set of processes that handled the
-- activity start. The vast majority of cases should be a single process.
-- However it is possible that the process dies during the activity launch
-- and is respawned.
DROP TABLE IF EXISTS launch_processes;
CREATE TABLE launch_processes(launch_id INT, upid BIGINT, launch_type STRING);

INSERT INTO launch_processes(launch_id, upid, launch_type)
-- This is intentionally a materizlied query. For some reason, if we don't
-- materialize, we end up with a query which is an order of magnitude slower :(
WITH launch_with_type AS MATERIALIZED (
  SELECT
    launch_id,
    upid,
    CASE
      -- type parsed from platform event takes precedence if available
      WHEN launch_type IS NOT NULL THEN launch_type
      WHEN bind_app > 0 AND a_start > 0 AND a_resume > 0 THEN 'cold'
      WHEN a_start > 0 AND a_resume > 0 THEN 'warm'
      WHEN a_resume > 0 THEN 'hot'
      ELSE NULL
    END AS launch_type
  FROM (
    SELECT
      l.id AS launch_id,
      l.launch_type,
      p.upid,
      LAUNCH_INDICATOR_SLICE_COUNT(l.ts, l.ts_end, t.utid, 'bindApplication') AS bind_app,
      LAUNCH_INDICATOR_SLICE_COUNT(l.ts, l.ts_end, t.utid, 'activityStart') AS a_start,
      LAUNCH_INDICATOR_SLICE_COUNT(l.ts, l.ts_end, t.utid, 'activityResume') AS a_resume
    FROM launches l
    JOIN android_process_metadata_table p ON (
      l.package = p.package_name
      -- If the package list data source was not enabled in the trace, nothing
      -- will match the above constraint so also match any process whose name
      -- is a prefix of the package name.
      OR (
        (SELECT COUNT(1) = 0 FROM package_list)
        AND p.process_name GLOB l.package || '*'
      )
      )
    JOIN thread t ON (p.upid = t.upid AND t.is_main_thread)
  )
)
SELECT *
FROM launch_with_type
WHERE launch_type IS NOT NULL;

-- Checks if the duration of two spans overlap, given the start and end time stamps.
SELECT CREATE_FUNCTION(
  'IS_SPANS_OVERLAPPING(ts1 LONG, ts_end1 LONG, ts2 LONG, ts_end2 LONG)',
  'BOOL',
  '
    SELECT (IIF($ts1 < $ts2, $ts2, $ts1)
      < IIF($ts_end1 < $ts_end2, $ts_end1, $ts_end2))
  '
);

-- Tracks all main process threads.
DROP VIEW IF EXISTS launch_threads;
CREATE VIEW launch_threads AS
SELECT
  launches.id AS launch_id,
  launches.ts AS ts,
  launches.dur AS dur,
  thread.utid AS utid,
  thread.name AS thread_name,
  thread.is_main_thread AS is_main_thread
FROM launches
JOIN launch_processes ON (launches.id = launch_processes.launch_id)
JOIN thread USING (upid);
