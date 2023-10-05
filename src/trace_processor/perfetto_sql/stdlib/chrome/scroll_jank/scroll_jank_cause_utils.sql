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

-- Function to retrieve the thread id of the thread on a particular process, if
-- the name of that process is known.
--
-- @arg upid INT               The process id that the thread is on.
-- @arg thread STRING          The name of the thread.
-- @column tid INT             The thread id of the thread.
CREATE PERFETTO FUNCTION chrome_find_tid_by_upid_and_name(
  upid INT,
  thread_name STRING)
RETURNS TABLE (
  tid INT
) AS
SELECT
  DISTINCT tid
FROM thread_slice
WHERE upid = $upid
  AND thread_name = $thread_name;

-- Function to retrieve the track id of the thread on a particular process if
-- there are any slices during a particular EventLatency slice duration; this
-- upid/thread combination refers to a cause of Scroll Jank.
--
-- @arg event_latency_id INT   The slice id of an EventLatency slice.
-- @arg upid INT               The process id that the thread is on.
-- @arg thread STRING          The name of the thread.
-- @column track_id INT        The track id associated with |thread| on the
--                             process with |upid|.
CREATE PERFETTO FUNCTION chrome_select_scroll_jank_cause_track(
  event_latency_id INT,
  upid INT,
  thread_name STRING)
RETURNS TABLE(
  track_id INT
) AS
SELECT
 DISTINCT track_id
FROM thread_slice
WHERE tid IN
  (
    SELECT
      tid
    FROM chrome_find_tid_by_upid_and_name($upid, $thread_name)
  )
  AND ts >= (SELECT ts FROM slice WHERE id = $event_latency_id LIMIT 1)
  AND ts <= (SELECT ts + dur FROM slice WHERE id = $event_latency_id LIMIT 1);
