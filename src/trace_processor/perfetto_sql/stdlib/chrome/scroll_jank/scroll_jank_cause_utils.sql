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

-- Function to retrieve the track id of the thread on the same renderer process
-- as a particular EventLatency slice ID. Note that this thread will be the
-- same as a scroll jank cause for certain EventLatency stages.
--
-- @arg id INT                 The slice id of an EventLatency slice.
-- @arg thread STRING          The name of the thread on the Renderer process.
-- @column track_id INT        The track id associated with |thread| on the
--                             Renderer process.
CREATE PERFETTO FUNCTION chrome_select_renderer_cause(id INT, thread STRING)
RETURNS TABLE(
    track_id INT
) AS
WITH utids AS (
  SELECT
    t.utid
  FROM slice s
    JOIN process_track pt ON s.track_id = pt.id
    JOIN thread t ON pt.upid = t.upid
  WHERE s.id = $id
    AND t.name = $thread
)
SELECT
  DISTINCT s.track_id
FROM slice s
  JOIN thread_track tt ON s.track_id = tt.id
  JOIN thread t USING(utid)
WHERE
  t.utid IN (SELECT utid FROM utids)
  -- Ensure there are slices on this particular track during the EventLatency;
  -- otherwise there is nothing to help with causal analysis.
  AND s.ts >= (SELECT ts FROM slice WHERE id = $id LIMIT 1)
  AND s.ts <= (SELECT ts + dur FROM slice WHERE id = $id LIMIT 1);

-- Function to retrieve the track id of the thread on the Browser or GPU
-- processes. These are not necessarily tied to the EventLatency slice.
--
-- @arg id INT                 The slice id of an EventLatency slice.
-- @arg thread STRING          The name of the thread on the Renderer process.
-- @column track_id INT        The track id associated with |thread| on the
--                             Renderer process.
CREATE PERFETTO FUNCTION chrome_select_browser_gpu_cause(id INT, thread STRING)
RETURNS TABLE(
    track_id INT
) AS
SELECT
  DISTINCT s.track_id
FROM slice s
  JOIN thread_track tt ON s.track_id = tt.id
  JOIN thread t USING(utid)
WHERE
  t.name = ${thread}
  -- Ensure there are slices on this particular track during the EventLatency;
  -- otherwise there is nothing to help with causal analysis.
  AND s.ts >= (SELECT ts FROM slice WHERE id = $id LIMIT 1)
  AND s.ts <= (SELECT ts + dur FROM slice WHERE id = $id LIMIT 1);