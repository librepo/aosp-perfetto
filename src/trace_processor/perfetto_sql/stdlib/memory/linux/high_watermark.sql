--
-- Copyright 2024 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the 'License');
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an 'AS IS' BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.

INCLUDE PERFETTO MODULE memory.linux.process;

CREATE PERFETTO TABLE _memory_high_watermark_per_process_table AS
WITH with_rss AS (
    SELECT
        ts,
        dur,
        upid,
        COALESCE(file_rss, 0) + COALESCE(anon_rss, 0) + COALESCE(shmem_rss, 0) AS rss
    FROM _memory_rss_and_swap_per_process_table
)
SELECT
    ts,
    dur,
    upid,
    rss,
    MAX(rss) OVER (PARTITION BY upid ORDER BY ts) AS high_watermark
FROM with_rss;

-- For each process fetches the memory high watermark until or during
-- timestamp.
CREATE PERFETTO VIEW memory_high_watermark_per_process
(
    -- Timestamp
    ts INT,
    -- Duration
    dur INT,
    -- Upid of the process
    upid INT,
    -- Pid of the process
    pid INT,
    -- Name of the process
    process_name STRING,
    -- Total RSS value. Sum of `anon_rss`, `file_rss` and `shmem_rss`. Returns
    -- value even if one of the values is NULL.
    rss INT,
    -- Maximum `rss` value until now
    high_watermark INT
) AS
SELECT
    ts,
    dur,
    upid,
    pid,
    name AS process_name,
    rss,
    high_watermark
FROM _memory_high_watermark_per_process_table
JOIN process USING (upid);