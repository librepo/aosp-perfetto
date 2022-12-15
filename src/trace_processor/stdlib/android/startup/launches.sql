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

-- Launching events per package.
-- The start of the launching event corresponds to the end of the AM handling
-- the startActivity intent, whereas the end corresponds to the first frame drawn.
-- Only successful app launches have a launching event.
-- @column ts       Starting timestamp of launch.
-- @column dur      Duration of launch.
-- @column ts_end   End timestamp of launch.
-- @package_name    Package name.

SELECT IMPORT('common.slices');
SELECT IMPORT('android.process_metadata');

-- All activity launching events.
--
-- @column ts           Timestamp of launch start.
-- @column ts_end       Timestamp of launch end.
-- @column dur          Launch duration.
-- @column package_name Package name.
CREATE TABLE android_launching_events AS
SELECT
  ts,
  dur,
  ts + dur AS ts_end,
  STR_SPLIT(s.name, ": ", 1) AS package_name
FROM slice s
JOIN process_track t ON s.track_id = t.id
JOIN process USING(upid)
WHERE
  s.name GLOB 'launching: *'
  AND (process.name IS NULL OR process.name = 'system_server');

--
-- Gather all launches data
--

CREATE TABLE internal_all_launches(
  sdk STRING,
  id INTEGER BIGINT,
  ts BIGINT,
  ts_end BIGINT,
  dur BIGINT,
  package STRING,
  launch_type STRING
);

--
-- Table for min sdk33
--

CREATE VIEW internal_launch_async_events AS
SELECT
  ts,
  dur,
  SUBSTR(name, 19) AS id
FROM slice
WHERE
  name GLOB 'launchingActivity#*'
  AND dur != 0
  AND INSTR(name, ':') = 0;

CREATE VIEW internal_launch_complete_events AS
SELECT
  STR_SPLIT(completed, ':', 0) AS id,
  STR_SPLIT(completed, ':', 2) AS package_name,
  CASE
    WHEN STR_SPLIT(completed, ':', 1) = 'completed-hot' THEN 'hot'
    WHEN STR_SPLIT(completed, ':', 1) = 'completed-warm' THEN 'warm'
    WHEN STR_SPLIT(completed, ':', 1) = 'completed-cold' THEN 'cold'
    ELSE NULL
  END AS launch_type,
  MIN(ts)
FROM (
  SELECT ts, SUBSTR(name, 19) AS completed
  FROM slice
  WHERE
    dur = 0
    -- Originally completed was unqualified, but at some point we introduced
    -- the startup type as well
    AND name GLOB 'launchingActivity#*:completed*:*'
)
GROUP BY 1, 2, 3;

INSERT INTO internal_all_launches
SELECT
  "minsdk33",
  id,
  ts,
  ts + dur AS ts_end,
  dur,
  package_name,
  launch_type
FROM internal_launch_async_events
JOIN internal_launch_complete_events USING (id);

--
-- Table for minsdk29
--

-- Marks the beginning of the trace and is equivalent to when the statsd launch
-- logging begins.
CREATE VIEW internal_activity_intent_received AS
SELECT ts FROM slice
WHERE name = 'MetricsLogger:launchObserverNotifyIntentStarted';

-- We partition the trace into spans based on posted activity intents.
-- We will refine these progressively in the next steps to only encompass
-- activity starts.
CREATE TABLE internal_activity_intent_recv_spans(id INT, ts BIGINT, dur BIGINT);

INSERT INTO internal_activity_intent_recv_spans
SELECT
  ROW_NUMBER()
  OVER(ROWS BETWEEN UNBOUNDED PRECEDING AND UNBOUNDED FOLLOWING) AS id,
  ts,
  LEAD(ts, 1, (SELECT end_ts FROM trace_bounds)) OVER(ORDER BY ts) - ts AS dur
FROM internal_activity_intent_received
ORDER BY ts;

-- Filter activity_intent_recv_spans, keeping only the ones that triggered
-- a launch.
CREATE VIEW internal_launch_partitions AS
SELECT * FROM internal_activity_intent_recv_spans AS spans
WHERE 1 = (
  SELECT COUNT(1)
  FROM android_launching_events
  WHERE android_launching_events.ts BETWEEN spans.ts AND spans.ts + spans.dur);

-- Successful activity launch. The end of the 'launching' event is not related
-- to whether it actually succeeded or not.
CREATE VIEW internal_activity_intent_launch_successful AS
SELECT ts FROM slice
WHERE name = 'MetricsLogger:launchObserverNotifyActivityLaunchFinished';

-- Use the starting event package name. The finish event package name
-- is not reliable in the case of failed launches.
INSERT INTO internal_all_launches
SELECT
  "minsdk29",
  lpart.id AS id,
  lpart.ts AS ts,
  le.ts_end AS ts_end,
  le.ts_end - lpart.ts AS dur,
  package_name AS package,
  NULL AS launch_type
FROM internal_launch_partitions AS lpart
JOIN android_launching_events le ON
  (le.ts BETWEEN lpart.ts AND lpart.ts + lpart.dur)
  AND (le.ts_end BETWEEN lpart.ts AND lpart.ts + lpart.dur)
WHERE (
  SELECT COUNT(1)
  FROM internal_activity_intent_launch_successful AS successful
  WHERE successful.ts BETWEEN lpart.ts AND lpart.ts + lpart.dur
) > 0;

--
-- Table for maxsdk28
--


INSERT INTO internal_all_launches
SELECT
  "maxsdk28",
  ROW_NUMBER() OVER(ORDER BY ts) AS id,
  le.ts AS ts,
  le.ts_end AS ts_end,
  le.ts_end - le.ts AS dur,
  package_name AS package,
  NULL AS launch_type
FROM android_launching_events le
ORDER BY ts;

--
-- Create launches
--

-- All activity launches in the trace, keyed by ID.
-- Populated by different scripts depending on the platform version / contents.
--
-- @column id           Id.
-- @column ts           Timestamp of launch start.
-- @column ts_end       Timestamp of launch end.
-- @column dur          Launch duration.
-- @column package      Package name.
-- @column launch_type  Launch type.
CREATE TABLE android_launches(
  id INTEGER PRIMARY KEY,
  ts BIGINT,
  ts_end BIGINT,
  dur BIGINT,
  package STRING,
  launch_type STRING
);

INSERT INTO android_launches
SELECT id, ts, ts_end, dur, package, launch_type FROM
internal_all_launches WHERE ( CASE
  WHEN SLICE_COUNT('launchingActivity#*:*') > 0
    THEN sdk = "minsdk33"
  WHEN SLICE_COUNT('MetricsLogger:*') > 0
    THEN sdk = "minsdk29"
  ELSE sdk = "maxsdk28"
  END);

--
-- Create launch processes
--

-- Create a table containing only the slices which are necessary for determining
-- whether a launch happened
CREATE TABLE internal_launch_indicator_slices AS
SELECT ts, name, track_id
FROM slice
WHERE name IN ('bindApplication', 'activityStart', 'activityResume');

SELECT CREATE_FUNCTION(
  'INTERNAL_LAUNCH_INDICATOR_SLICE_COUNT(start_ts LONG, end_ts LONG, utid INT, name STRING)',
  'INT',
  '
    SELECT COUNT(1)
    FROM thread_track t
    JOIN internal_launch_indicator_slices s ON s.track_id = t.id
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
-- @column launch_id    Launch id.
-- @column upid         Upid of process on which activity was launched.
-- @column launch_type  Type of the launch.
CREATE TABLE android_launch_processes AS
-- This is intentionally a materialized query. For some reason, if we don't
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
      INTERNAL_LAUNCH_INDICATOR_SLICE_COUNT(l.ts, l.ts_end, t.utid, 'bindApplication') AS bind_app,
      INTERNAL_LAUNCH_INDICATOR_SLICE_COUNT(l.ts, l.ts_end, t.utid, 'activityStart') AS a_start,
      INTERNAL_LAUNCH_INDICATOR_SLICE_COUNT(l.ts, l.ts_end, t.utid, 'activityResume') AS a_resume
    FROM android_launches l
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

--
-- Other
--

-- Tracks all main process threads.
--
-- @column launch_id      Id of the launch.
-- @column ts             Timestamp of launch start.
-- @column dur            Duration of launch.
-- @column utid           Utid of the thread.
-- @column thread_name    Name of the thread.
-- @column is_main_thread Thread is a main thread.
CREATE VIEW android_launch_threads AS
SELECT
  launches.id AS launch_id,
  launches.ts AS ts,
  launches.dur AS dur,
  thread.utid AS utid,
  thread.name AS thread_name,
  thread.is_main_thread AS is_main_thread
FROM android_launches launches
JOIN android_launch_processes ON (launches.id = android_launch_processes.launch_id)
JOIN thread USING (upid);

---
--- Functions
---

-- View containing all the slices for all launches. 
--
-- Generally, this view should not be used. Instead, one of the view functions
-- which wrap this view should be used.
-- @column launch_ts      Timestamp of launch start.
-- @column launch_ts_end  Timestamp of launch end.
-- @column launch_id      Launch ID.
-- @column utid           UTID of thread with slice.
-- @column thread_name    Name of thread.
-- @column is_main_thread Whether it is main thread.
-- @column arg_set_id     Arg set id.
-- @column slice_id       Slice ID.
-- @column slice_name     Name of slice.
-- @column slice_ts       Timestamp of slice start.
-- @column slice_dur      Slice duration.
CREATE VIEW android_thread_slices_for_all_launches AS
SELECT
  lt.ts AS launch_ts,
  lt.ts + lt.dur AS launch_ts_end,
  lt.launch_id AS launch_id,
  lt.utid AS utid,
  lt.thread_name AS thread_name,
  lt.is_main_thread AS is_main_thread,
  slice.arg_set_id AS arg_set_id,
  slice.id as slice_id,
  slice.name AS slice_name,
  slice.ts AS slice_ts,
  slice.dur AS slice_dur
FROM android_launch_threads lt
JOIN thread_track USING (utid)
JOIN slice ON (slice.track_id = thread_track.id)
WHERE slice.ts BETWEEN lt.ts AND lt.ts + lt.dur;

-- Given a launch id and GLOB for a slice name, returns columns for matching slices.
-- @arg launch_id INT     Id of launch.
-- @arg slice_name STRING Glob of the slice.
-- @column slice_name     Name of the slice.
-- @column slice_ts       Timestamp of start of the slice.
-- @column slice_dur      Duration of the slice.
-- @column thread_name    Name of the thread with the slice.
-- @column arg_set_id     Arg set id.
SELECT CREATE_VIEW_FUNCTION(
  'ANDROID_SLICES_FOR_LAUNCH_AND_SLICE_NAME(launch_id INT, slice_name STRING)',
  'slice_name STRING, slice_ts INT, slice_dur INT, thread_name STRING, arg_set_id INT',
  '
    SELECT slice_name, slice_ts, slice_dur, thread_name, arg_set_id
    FROM android_thread_slices_for_all_launches
    WHERE launch_id = $launch_id AND slice_name GLOB $slice_name
  '
);

-- Returns long binder transaction slices for a given launch id.
-- @arg launch_id INT     Id of launch
-- @arg threshold DOUBLE  Only return slices with duration over threshold.
-- @column id             Slice id.
-- @column slice_dur      Slice duration.
-- @column thread_name    Name of the thread with slice.
-- @column process        Name of the process with slice
-- @column arg_set_id     Arg set id
-- @column is_main_thread Whether is main thread.
SELECT CREATE_VIEW_FUNCTION(
  'ANDROID_BINDER_TRANSACTION_SLICES_FOR_LAUNCH(launch_id INT, threshold DOUBLE)',
  'id INT, slice_dur INT, thread_name STRING, process STRING, arg_set_id INT, is_main_thread BOOL',
  '
    SELECT slice_id as id, slice_dur, thread_name, process.name as process, s.arg_set_id, is_main_thread
    FROM android_thread_slices_for_all_launches s
    JOIN process ON (
      EXTRACT_ARG(s.arg_set_id, "destination process") = process.pid
    )
    WHERE launch_id = $launch_id AND slice_name GLOB "binder transaction" AND slice_dur > $threshold
  '
);