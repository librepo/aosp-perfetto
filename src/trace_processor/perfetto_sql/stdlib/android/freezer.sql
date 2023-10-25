--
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
--

CREATE TABLE freeze
AS
SELECT ts, str_split(str_split(name, ':', 1), ' ', 0) AS pid, 'freeze' AS type
FROM slice
WHERE name GLOB 'Freeze *:*';

CREATE TABLE unfreeze
AS
SELECT ts, str_split(str_split(name, ':', 1), ' ', 0) AS pid, 'unfreeze' AS type
FROM slice
WHERE name GLOB 'Unfreeze *:*';

CREATE TABLE freezer
AS
WITH
  y AS (
    SELECT * FROM freeze
    UNION ALL
    SELECT * FROM unfreeze
  ),
  x AS (
    SELECT
      type,
      CAST(pid AS int) AS pid,
      ts,
      ifnull(lead(ts) OVER (PARTITION BY pid ORDER BY ts), end_ts) - ts AS dur
    FROM y, trace_bounds
  )
SELECT process.upid, 1 AS is_frozen, ts, dur
FROM x
JOIN process
  USING (pid)
WHERE x.type LIKE 'freeze' AND name IS NOT NULL;
