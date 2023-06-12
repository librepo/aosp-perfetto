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

select import('common.cpus');
select import('common.thread_states');

-- All thread_states with related thread and (if available), process info,
-- as well as a few high-level related stats.
--
-- @column id                 Alias for `thread_state.id`.
-- @column type               Alias for `thread_state.type`.
-- @column ts                 Alias for `thread_state.ts`.
-- @column dur                Alias for `thread_state.dur`.
-- @column state              Result of HUMAN_READABLE_THREAD_STATE for this thread state.
-- @column cpu                Alias for `thread_state.cpu`.
-- @column cpu_size           Result of GUESS_CPU_SIZE call for this cpu.
-- @column utid               Alias for `thread_state.utid`.
-- @column thread_name        Alias for `thread.name`.
-- @column tid                Alias for `thread.tid`
-- @column upid               Alias for `process.upid`.
-- @column process_name       Alias for `process.name`.
-- @column pid                Alias for `process.pid`.
-- @column io_wait            Alias for `thread_state.io_wait`.
-- @column blocked_function   Alias for `thread_state.blocked_function`.
-- @column waker_utid         Alias for `thread_state.waker_utid`.
-- @column waker_thread_name  Thread name for the waker thread.
-- @column waker_tid          Tid for the waker thread.
-- @column waker_upid         Upid for the waker process.
-- @column waker_process_name Process name for the waker process.
-- @column waker_pid          Pid for the waker process.
-- @column irq_context        Alias for `thread_state.irq_context`.
-- @column priority           Alias for `sched.priority`.
-- @column cpu_frequency      Alias for `sched.cpu_frequency`.
-- @column has_migrated_cpu   Whether the thread has migrated to a different cpu compared to the previous "Running" state.
CREATE VIEW experimental_thread_state AS
SELECT
  thread_state.id,
  thread_state.type,
  thread_state.ts,
  thread_state.dur,
  HUMAN_READABLE_THREAD_STATE_NAME(thread_state.id) as state,
  thread_state.cpu,
  GUESS_CPU_SIZE(thread_state.cpu) AS cpu_size,
  thread_state.utid,
  thread.name AS thread_name,
  thread.tid,
  process.upid,
  process.name AS process_name,
  process.pid,
  thread_state.io_wait,
  thread_state.blocked_function,
  thread_state.waker_utid,
  waker_thread.name AS waker_thread_name,
  waker_thread.tid AS waker_tid,
  waker_process.upid AS waker_upid,
  waker_process.name AS waker_process_name,
  waker_process.pid AS waker_pid,
  thread_state.irq_context,
  (
    SELECT sched.priority
    FROM sched
    WHERE sched.utid = thread_state.utid
      AND sched.cpu = thread_state.cpu
      AND ts = thread_state.ts
  ) AS priority,
  IIF(
    thread_state.state = 'Running',
    AVERAGE_CPU_FREQUENCY_FOR_RANGE(thread_state.cpu, thread_state.ts, thread_state.dur),
    NULL
   ) AS cpu_frequency,
  -- We check whether the previous 'Running state' has a different cpu than the current one
  -- by using the LAG window function over partition over utid and state.
  (thread_state.cpu != LAG(thread_state.cpu) OVER (
   PARTITION BY thread_state.utid, thread_state.state
   ORDER BY thread_state.ts
  )) AS has_migrated_cpu
FROM thread_state
JOIN thread USING (utid)
LEFT JOIN process USING (upid)
LEFT JOIN thread waker_thread ON waker_thread.utid = thread_state.waker_utid
LEFT JOIN process waker_process ON waker_thread.upid = waker_process.upid