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
CREATE VIEW internal_non_running_thread_state
AS SELECT ts, dur, utid, state FROM thread_state WHERE state != 'Running';

CREATE VIEW internal_running_thread_span
AS
WITH
  x AS (
    SELECT ts, cpu, utid, priority
    FROM sched
  )
SELECT ts, cpu, utid, priority, (LEAD(ts) OVER (PARTITION BY utid ORDER BY ts) - ts) AS dur FROM x;

CREATE VIRTUAL TABLE internal_sp_non_running_thread_state
USING
  SPAN_LEFT_JOIN(
    internal_non_running_thread_state PARTITIONED utid,
    internal_running_thread_span PARTITIONED utid);

-- All thread_states with data about the last sched slice for the thread
--
-- @column ts                 Timestamp of thread_state.
-- @column dur                Duration of the thread_state.
-- @column utid               Utid of thread with slice.
-- @column state              Thread state of the thread_state
-- @column cpu                CPU the thread is running or blocked on.
-- @column priority           Priority of the thread
CREATE TABLE all_sched_thread_states
AS
SELECT * FROM internal_sp_non_running_thread_state
UNION ALL
SELECT ts, dur, utid, 'Running' AS state, cpu, priority FROM sched;
