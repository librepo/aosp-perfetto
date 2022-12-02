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

SELECT RUN_METRIC(
  'chrome/chrome_input_to_browser_intervals_template.sql',
  'slice_table_name', 'slice',
  'function_prefix', ''
);

-- Needed for calculating chrome input to browser intervals.
-- Input IPCs are not necessarily always long tasks, so put the associated
-- IPCs
DROP TABLE IF EXISTS long_tasks_input_mojo_slices_tbl;
CREATE TABLE long_tasks_input_mojo_slices_tbl AS
SELECT * FROM QUERY_MOJO_IPC("scheduler.long_tasks", 'InputTask_ProcessingTime');

SELECT CREATE_FUNCTION(
  'GET_MOJO_LONG_TASK_PARENT_INTERFACE_TAG(id LONG)',
  'STRING',
  'SELECT
    interface_name
    FROM
    (SELECT MAX(mojo.id),
    interface_name
      FROM ((SELECT id FROM ancestor_slice(($id))
             UNION
             SELECT slice.id as id FROM PRECEDING_FLOW(($id)) flow
        	 JOIN slice ON flow.slice_out = slice.id) candidates
    JOIN long_tasks_input_mojo_slices_tbl mojo
    ON mojo.id = candidates.id
      OR (SELECT COUNT() FROM ancestor_slice(candidates.id) parents
      WHERE parents.id = mojo.id) > 0))'
);

DROP TABLE IF EXISTS chrome_input_to_browser_intervals_long_tasks;
CREATE TABLE chrome_input_to_browser_intervals_long_tasks
AS
SELECT
  (SELECT ts FROM WHERE id = window_start_id) AS window_start_ts,
  window_start_id,
  window_end_ts,
  window_end_id,
  blocked_gesture,
  upid,
  GET_SCROLL_TYPE(blocked_gesture, GET_MOJO_LONG_TASK_PARENT_INTERFACE_TAG(window_end_id)) AS scroll_type
FROM chrome_input_to_browser_interval_slice_ids;