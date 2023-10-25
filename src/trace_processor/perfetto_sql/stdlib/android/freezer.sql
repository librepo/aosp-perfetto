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
--

INCLUDE PERFETTO MODULE common.timestamps;

-- All frozen processes and their frozen duration.
CREATE PERFETTO TABLE android_freezer_events (
  -- Upid of frozen process
  upid INT,
  -- Pid of frozen process
  pid INT,
  -- Name of frozen process.
  process_name STRING,
  -- Timestamp process was frozen.
  ts INT,
  -- Duration process was frozen for.
  dur INT
  )
AS
WITH
  freeze AS (
    SELECT ts, str_split(str_split(name, ':', 1), ' ', 0) AS pid, 'freeze' AS type
    FROM slice
    WHERE name GLOB 'Freeze *:*'
  ),
  unfreeze AS (
    SELECT ts, str_split(str_split(name, ':', 1), ' ', 0) AS pid, 'unfreeze' AS type
    FROM slice
    WHERE name GLOB 'Unfreeze *:*'
  ),
  merged AS (
    SELECT * FROM freeze
    UNION ALL
    SELECT * FROM unfreeze
  ),
  starts AS (
    SELECT
      type,
      CAST(pid AS int) AS pid,
      ts,
      ifnull(lead(ts) OVER (PARTITION BY pid ORDER BY ts), trace_end()) - ts AS dur
    FROM merged
  )
SELECT process.upid, process.pid, process.name AS process_name, ts, dur
FROM starts
JOIN process
  USING (pid)
WHERE starts.type = 'freeze' AND name IS NOT NULL;
