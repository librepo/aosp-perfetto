--
-- Copyright 2022 The Android Open Source Project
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

SELECT RUN_METRIC('chrome/chrome_tasks.sql');
SELECT RUN_METRIC('chrome/input_arrived_to_processing_intervals.sql');

-- Get the tasks that was running for more than 8ms within windows
-- that we could have started processing input but did not on the
-- main thread, because it was blocked by those tasks.
SELECT
  tasks.full_name AS full_name,
  AVG(tasks.dur / 1e6) AS avg_duration_ms,
  SUM(tasks.dur / 1e6) AS total_duration_ms,
  GROUP_CONCAT(id, '-') AS slice_ids,
  COUNT(*) AS count
FROM
  (
    (
      SELECT
        chrome_tasks.full_name AS full_name,
        chrome_tasks.dur AS dur,
        chrome_tasks.ts AS ts,
        chrome_tasks.id as id
      FROM
        chrome_tasks
      WHERE
        chrome_tasks.dur >= 8 * 1e6
        and chrome_tasks.thread_name = "CrBrowserMain"
    ) tasks
    JOIN begin_end_schedueling_window ON tasks.ts + tasks.dur > begin_end_schedueling_window.window_start
    AND tasks.ts + tasks.dur < begin_end_schedueling_window.window_end
  )
GROUP BY
  1