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
-- @column utid INT             The thread id of the thread.
CREATE PERFETTO FUNCTION find_utid_by_upid_and_name(
  upid INT,
  thread_name STRING)
RETURNS TABLE (
  utid INT
) AS
SELECT
  DISTINCT utid
FROM thread_slice
WHERE upid = $upid
  AND thread_name = $thread_name;
