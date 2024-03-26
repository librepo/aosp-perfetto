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

-- Previous runnable slice on the same thread.
-- For each "Running" thread state finds:
-- - previous "Runnable" (or runnable preempted) state.
-- - previous uninterrupted "Runnable" state with a valid waker thread.
CREATE PERFETTO TABLE sched_previous_runnable_on_thread(
    -- `thread_state.id` id.
    id INT,
    -- Previous running `thread_state.id`.
    prev_runnable_id INT,
    -- Previous uninterrupted running `thread_state.id` with valid waker
    -- thread.
    prev_wakeup_runnable_id INT
) AS
SELECT
  id,
  prev_runnable_id,
  prev_wakeup_runnable_id
FROM (
    SELECT
        id,
        state,
        MAX(id)
          FILTER (WHERE state != 'Running')
          OVER utid_part AS prev_runnable_id,
        MAX(id)
          FILTER (WHERE
            waker_utid IS NOT NULL
            AND (irq_context IS NULL OR irq_context != 1))
          OVER utid_part AS prev_wakeup_runnable_id
    FROM thread_state
    -- Optimal operation for state IN (R, R+, Running)
    WHERE state GLOB 'R*' AND dur != -1
    WINDOW utid_part AS (PARTITION BY utid ORDER BY id)
) x
WHERE state = 'Running'
ORDER BY id;

--
-- Finds all runnable states that are woken up by a process.
--
-- We achieve this by checking that the |thread_state.irq_context|
-- value is NOT 1. In otherwords, it is either 0 or NULL. The NULL check
-- is important to support older Android versions.
--
-- On older versions of Android (<U). We don't have IRQ context information,
-- so this table might contain wakeups from interrupt context, consequently, the
-- wakeup graph generated might not be accurate.
--
CREATE PERFETTO TABLE sched_runnable_states(
    -- `thread_state.id` of runnable state
    id INT
)
AS
SELECT
  id
FROM thread_state
WHERE
  dur != -1
  AND waker_utid IS NOT NULL
  AND (irq_context = 0 OR irq_context IS NULL);

-- Similar to |_runnable_state| but finds the first runnable state at thread.
--
-- Finds all runnable states finds the first runnable state on thread.
--
-- We achieve this by checking that the |thread_state.irq_context|
-- value is NOT 1. In otherwords, it is either 0 or NULL. The NULL check
-- is important to support older Android versions.
--
-- On older versions of Android (<U). We don't have IRQ context information,
-- so this table might contain wakeups from interrupt context, consequently, the
-- wakeup graph generated might not be accurate.
--
CREATE PERFETTO TABLE sched_first_runnable_state_on_thread(
    -- `thread_state.id` of first runnable state on thread
    id INT,
    -- `thread_state.utid` of the thread
    utid INT
)
AS
WITH
  first_state AS (
    SELECT
      MIN(id) AS id,
      utid
    FROM thread_state
    GROUP BY utid
  )
SELECT
  first_state.id,
  first_state.utid
FROM thread_state
JOIN first_state
  USING (id)
WHERE
  thread_state.dur != -1
  AND thread_state.state = 'R'
  AND (thread_state.irq_context = 0 OR thread_state.irq_context IS NULL);