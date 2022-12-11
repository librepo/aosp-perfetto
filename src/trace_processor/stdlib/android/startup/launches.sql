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