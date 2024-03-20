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

-- Previous runnable slice on the same thread.
-- For each |thread_state.id| finds the last running |thread_state| slice with
-- the same |thread_state.utid|.
CREATE PERFETTO TABLE sched_previous_runnable_slice_on_thread(
    -- `thread_state.id` id.
    id INT,
    -- Previous running `thread_state.id`.
    prev_runnable_id INT
) AS
SELECT
  id,
  MAX(id)
    FILTER (WHERE state GLOB 'R*')
    OVER (PARTITION BY utid ORDER BY id ASC) AS prev_runnable_id
FROM thread_state
ORDER BY id;