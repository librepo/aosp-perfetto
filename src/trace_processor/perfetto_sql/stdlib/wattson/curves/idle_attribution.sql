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

INCLUDE PERFETTO MODULE intervals.intersect;
INCLUDE PERFETTO MODULE wattson.curves.grouped;
INCLUDE PERFETTO MODULE viz.summary.threads_w_processes;

CREATE PERFETTO MACRO _ii_table(tab TableOrSubquery)
RETURNS TableOrSubquery AS (SELECT _auto_id AS id, * FROM $tab);

-- Filter threads to only contain utid = 0 (swapper), and also use LEAD(utid) to
-- get the next utid, which is the utid of the thread causing idle exit
CREATE PERFETTO TABLE _filtered_threads_w_next AS
WITH filtered AS(
  SELECT
    ts,
    dur,
    utid,
    LEAD(utid) OVER (PARTITION BY cpu ORDER BY ts) as next_utid,
    cpu
  FROM _sched_w_thread_process_package_summary
)
SELECT
  ts,
  dur,
  next_utid,
  cpu
FROM filtered
WHERE utid = 0;

-- Gets slices of power estimates on a per CPU basis. Filters so that only
-- non-zero estimate slices are returned, and returns NULL if CPU is not defined
-- for the device
CREATE PERFETTO MACRO _nonzero_estimates(cpu Expr, estimate_col ColumnName)
RETURNS TableOrSubquery AS
(
  SELECT ts, dur, $cpu as cpu, $estimate_col as estimate_mw
  FROM _system_state_mw
  -- short circuits so that only CPUs defined for this device are included
  WHERE estimate_mw != 0
    AND EXISTS (SELECT cpu FROM _dev_cpu_policy_map WHERE $cpu = cpu)
);

-- "Unpivot" the estimates table
CREATE PERFETTO TABLE _cpu_unioned_estimates AS
  SELECT * FROM _nonzero_estimates!(0, cpu0_mw)
  UNION ALL
  SELECT * FROM _nonzero_estimates!(1, cpu1_mw)
  UNION ALL
  SELECT * FROM _nonzero_estimates!(2, cpu2_mw)
  UNION ALL
  SELECT * FROM _nonzero_estimates!(3, cpu3_mw)
  UNION ALL
  SELECT * FROM _nonzero_estimates!(4, cpu4_mw)
  UNION ALL
  SELECT * FROM _nonzero_estimates!(5, cpu5_mw)
  UNION ALL
  SELECT * FROM _nonzero_estimates!(6, cpu6_mw)
  UNION ALL
  SELECT * FROM _nonzero_estimates!(7, cpu7_mw);

CREATE PERFETTO TABLE _idle_transition_cost AS
SELECT
  ii.ts,
  ii.dur,
  ii.cpu,
  threads.next_utid as attributing_utid,
  power.estimate_mw
FROM _interval_intersect!(
  (
    _ii_table!(_filtered_threads_w_next),
    _ii_table!(_cpu_unioned_estimates)
  ),
  (cpu)
) ii
JOIN _filtered_threads_w_next as threads ON threads._auto_id = id_0
JOIN _cpu_unioned_estimates as power ON power._auto_id = id_1;

