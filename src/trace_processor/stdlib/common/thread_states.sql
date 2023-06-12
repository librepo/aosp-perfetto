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


-- TODO(altimin): this doesn't handle some corner cases which thread_state.ts
-- handles (as complex strings manipulations in SQL are pretty painful),
-- but they are pretty niche.
SELECT CREATE_FUNCTION(
'INTERNAL_TRANSLATE_THREAD_STATE_NAME(name STRING)',
'STRING',
'
SELECT CASE $name
WHEN "Running" THEN "Running"
WHEN "R" THEN "Runnable"
WHEN "R+" THEN "Runnable (Preempted)"
WHEN "S" THEN "Sleeping"
WHEN "D" THEN "Uninterruptible Sleep"
WHEN "T" THEN "Stopped"
WHEN "t" THEN "Traced"
WHEN "X" THEN "Exit (Dead)"
WHEN "Z" THEN "Exit (Zombie)"
WHEN "x" THEN "Task Dead"
WHEN "I" THEN "Idle"
WHEN "K" THEN "Wakekill"
WHEN "W" THEN "Waking"
WHEN "P" THEN "Parked"
WHEN "N" THEN "No Load"
ELSE $name
END
');

-- Returns a human-readable name for a thread state.
-- @arg id INT  Thread state id.
-- @ret STRING  Human-readable name for the thread state.
SELECT CREATE_FUNCTION(
'HUMAN_READABLE_THREAD_STATE_NAME(id INT)',
'STRING',
'
WITH data AS (
  SELECT
    INTERNAL_TRANSLATE_THREAD_STATE_NAME(state) AS state,
    (CASE io_wait
      WHEN 1 THEN " (IO)"
      WHEN 0 THEN " (non-IO)"
      ELSE ""
    END) AS io_wait
  FROM thread_state
  WHERE id = $id
)
SELECT
  printf("%s%s", state, io_wait)
FROM data
');