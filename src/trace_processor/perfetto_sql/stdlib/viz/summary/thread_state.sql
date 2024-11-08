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

CREATE PERFETTO TABLE _thread_state_with_context AS
SELECT
  ts.id AS threadStateSqlId, 
  sched.id AS schedSqlId,
  ts.ts,
  ts.dur,
  ts.cpu,
  ts.state,
  ts.blocked_function AS blockedFunction,
  ts.io_wait AS ioWait,
  ts.utid AS utid,
  ts.waker_utid AS wakerUtid,
  ts.waker_id AS wakerId,
  ts.irq_context AS wakerInterruptCtx,
  sched.priority
FROM thread_state ts
LEFT JOIN sched USING (utid, ts);