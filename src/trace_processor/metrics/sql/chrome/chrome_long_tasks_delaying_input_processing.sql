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
--
-- WARNING: This metric should not be used as a source of truth. It is under
--          active development and the values & meaning might change without
--          notice.

SELECT RUN_METRIC(
  'chrome/chrome_long_tasks.sql'
);

-- Needed for calculating chrome input to browser intervals.
-- Input IPCs are not necessarily always long tasks, hence a new slice name.
DROP TABLE IF EXISTS long_tasks_input_mojo_slices_tbl;
CREATE TABLE long_tasks_input_mojo_slices_tbl AS
SELECT *
FROM
SELECT_MOJO_SLICES('scheduler.long_tasks', 'InterestingTask_ProcessingTime');

-- Input tasks/flows are recorded the same way as they are in top-level
-- slices, just with the new category. As such, we can utilize the existing
-- input to browser interval base calculations. Given that this calculation is
-- maintained, calculating chrome tasks delaying input will also be the same,
-- just using the long-task based tables instead of chrome_tasks.
SELECT RUN_METRIC(
  'chrome/chrome_tasks_delaying_input_processing_template.sql',
  'duration_causing_jank_ms', 4,
  'mojo_table', 'long_tasks_input_mojo_slices_tbl',
  'task_table_name', 'chrome_long_tasks',
  'slice_table_name', 'slice',
  'function_prefix', ''
);