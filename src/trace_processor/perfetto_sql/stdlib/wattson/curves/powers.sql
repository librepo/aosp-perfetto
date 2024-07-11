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

INCLUDE PERFETTO MODULE wattson.curves.ungrouped;

-- The most basic components of Wattson, all normalized to be in mW on a per
-- system state basis
CREATE PERFETTO TABLE _system_state_mw
AS
  SELECT ts, dur, 0 as cpu, cpu0_curve as estimate_mw
  FROM _system_state_curves
  UNION ALL
  SELECT ts, dur, 1 as cpu, cpu1_curve as estimate_mw
  FROM _system_state_curves
  UNION ALL
  SELECT ts, dur, 2 as cpu, cpu2_curve as estimate_mw
  FROM _system_state_curves
  UNION ALL
  SELECT ts, dur, 3 as cpu, cpu3_curve as estimate_mw
  FROM _system_state_curves
  UNION ALL
  SELECT ts, dur, 4 as cpu, cpu4_curve as estimate_mw
  FROM _system_state_curves
  WHERE 4 IN (SELECT cpu FROM _dev_cpu_policy_map)
  UNION ALL
  SELECT ts, dur, 5 as cpu, cpu5_curve as estimate_mw
  FROM _system_state_curves
  WHERE 5 IN (SELECT cpu FROM _dev_cpu_policy_map)
  UNION ALL
  SELECT ts, dur, 6 as cpu, cpu6_curve as estimate_mw
  FROM _system_state_curves
  WHERE 6 IN (SELECT cpu FROM _dev_cpu_policy_map)
  UNION ALL
  SELECT ts, dur, 7 as cpu, cpu7_curve as estimate_mw
  FROM _system_state_curves
  WHERE 7 IN (SELECT cpu FROM _dev_cpu_policy_map)
ORDER BY cpu;

CREATE PERFETTO TABLE _continuous_system_state_mw AS
WITH sequences AS(
  -- Concatenate time continuous slices
  SELECT
    ts,
    dur,
    estimate_mw,
    cpu,
    _auto_id -
    ROW_NUMBER() OVER (PARTITION BY cpu, estimate_mw ORDER BY _auto_id) as sequence
  FROM _system_state_mw
)
SELECT ts, SUM(dur) as dur, estimate_mw, cpu
FROM sequences
GROUP BY estimate_mw, sequence;

CREATE OR REPLACE PERFETTO TABLE _sched_thread_process AS
SELECT
  ts,
  dur,
  utid,
  upid,
  tid,
  pid,
  cpu,
  thread.name as t_name,
  process.name as p_name
FROM sched
JOIN thread USING (utid)
LEFT JOIN process USING (upid)
WHERE dur > 0;

DROP TABLE IF EXISTS _virtual_thread_process_power_joined;
CREATE VIRTUAL TABLE _virtual_thread_process_power_joined
  USING SPAN_JOIN(_sched_thread_process partitioned cpu, _continuous_system_state_mw partitioned cpu);

CREATE OR REPLACE PERFETTO TABLE _thread_process_power_joined AS
SELECT * FROM _virtual_thread_process_power_joined;
