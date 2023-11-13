-- Copyright 2023 The Android Open Source Project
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

-- Function to retrieve the chrome process ID for a surfaceflinger, as these are
-- attributed to the GPU but are recorded on a different data source (and track
-- group).
CREATE PERFETTO FUNCTION internal_get_process_id_for_surfaceflinger()
RETURNS TABLE (
    -- The process id for the surfaceflinger thread.
    upid INT
) AS
SELECT
 DISTINCT upid
FROM thread
WHERE name = 'surfaceflinger';

-- TODO(b/309937901): Add chrome instance id for multiple chromes/webviews in a
-- trace, as this may result in  multiple browser and GPU processes.
-- Function to retrieve the chrome process ID for a specific process type. Does
-- not retrieve the Renderer process, as this is determined when the
-- EventLatency is known. See function internal_get_process_id_for_event_latency
-- below.
CREATE PERFETTO FUNCTION internal_get_process_id_by_type(
  -- The process type: one of 'BROWSER' or 'GPU'.
  type STRING
)
RETURNS TABLE (
    -- The process id for the process type.
    upid INT
) AS
SELECT
 DISTINCT upid
FROM process
WHERE
  CASE
    WHEN $type = 'Browser' THEN name = 'Browser' OR name GLOB '*.chrome'
    WHEN $type = 'GPU' THEN name = 'Gpu' OR name GLOB '*.chrome:privileged_process*'
    ELSE false
  END;

-- Function to retrieve the chrome process ID that a given EventLatency slice
-- occurred on. This is the Renderer process.
CREATE PERFETTO FUNCTION internal_get_process_id_for_event_latency(
  -- The slice id for an EventLatency slice.
  id INT
)
RETURNS TABLE (
  -- The process id for the EventLatency.
  upid INT
) AS
SELECT
 DISTINCT pt.upid
FROM slice s
 JOIN process_track pt ON s.track_id = pt.id
WHERE s.id = $id;

-- Helper function to retrieve all of the upids for a given process, thread,
-- or EventLatency.
CREATE PERFETTO FUNCTION internal_get_process_id(
  -- The process type that the thread is on: one of 'BROWSER', 'RENDERER' or
  -- 'GPU'.
  type STRING,
  -- The name of the thread.
  thread STRING,
  -- The slice id of an EventLatency slice.
  event_latency_id INT)
RETURNS TABLE (
    upid INT
) AS
WITH all_upids AS (
  -- Renderer process upids
  SELECT
    $type AS process,
    $thread AS thread,
    $event_latency_id AS event_latency_id,
    upid
  FROM internal_get_process_id_for_event_latency($event_latency_id)
    WHERE $type = 'Renderer'
  UNION ALL
  -- surfaceflinger upids
  SELECT
    $type AS process,
    $thread AS thread,
    $event_latency_id AS event_latency_id,
    upid
  FROM internal_get_process_id_for_surfaceflinger()
    WHERE $type = 'GPU' AND $thread = 'surfaceflinger'
  UNION ALL
  -- Generic Browser and GPU process upids
  SELECT
    $type AS process,
    $thread AS thread,
    $event_latency_id AS event_latency_id,
    upid
  FROM internal_get_process_id_by_type($type)
  WHERE $type = 'Browser'
    OR ($type = 'GPU' AND $thread != 'surfaceflinger')
)
SELECT
  DISTINCT upid
FROM all_upids;

-- Function to retrieve the thread id of the thread on a particular process if
-- there are any slices during a particular EventLatency slice duration; this
-- upid/thread combination refers to a cause of Scroll Jank.
CREATE PERFETTO FUNCTION chrome_select_scroll_jank_cause_thread(
  -- The slice id of an EventLatency slice.
  event_latency_id INT,
  -- The process type that the thread is on: one of 'BROWSER', 'RENDERER' or
  -- 'GPU'.
  process_type STRING,
  -- The name of the thread.
  thread_name STRING)
RETURNS TABLE (
  -- The utid associated with |thread| on the process with |upid|.
  utid INT
) AS
WITH threads AS (
  SELECT
    DISTINCT utid
  FROM thread
  WHERE upid IN
    (
      SELECT DISTINCT
        upid
      FROM internal_get_process_id($process_type, $thread_name, $event_latency_id)
    )
    AND name = $thread_name
)
SELECT
 DISTINCT utid
FROM thread_slice
WHERE utid IN
  (
    SELECT
      utid
    FROM threads
  )
  AND ts >= (SELECT ts FROM slice WHERE id = $event_latency_id LIMIT 1)
  AND ts <= (SELECT ts + dur FROM slice WHERE id = $event_latency_id LIMIT 1);
