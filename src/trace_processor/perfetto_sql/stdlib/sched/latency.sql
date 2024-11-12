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

INCLUDE PERFETTO MODULE sched.runnable;

-- Scheduling latency of running thread states.
-- For each time the thread was running, returns the duration of the runnable
-- state directly before.
CREATE PERFETTO TABLE sched_latency_for_running_thread_state(
-- Running state of the thread. Alias of `thread_state.id`.
id INT,
-- Thread with running state. Alias of `thread.id`.
utid INT,
-- Runnable state before thread is "running". One of `thread_state.id`.
prev_runnable_id INT,
-- Scheduling latency of thread state. Taken as duration of runnable state
-- before the thread was "running".
latency INT
) AS
SELECT
    r.id,
    utid,
    prev_runnable_id,
    dur AS latency
FROM sched_previous_runnable_on_thread r
JOIN thread_state ON prev_runnable_id = thread_state.id;

