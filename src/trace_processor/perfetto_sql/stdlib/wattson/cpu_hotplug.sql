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

INCLUDE PERFETTO MODULE android.suspend;
INCLUDE PERFETTO MODULE wattson.device_infos;

-- Creates the hotplug slice(s) for each CPU defined to be the region when CPU
-- is off
CREATE PERFETTO TABLE _cpu_hotplug_offline AS
WITH base AS (
  SELECT
    ts, dur, arg_set_id,
    -- pivot these rows into columns
    MAX(CASE WHEN key = 'cpu' THEN int_value ELSE NULL END) AS cpu,
    MAX(CASE WHEN key = 'hp_cpu' THEN int_value ELSE NULL END) AS hp_cpu,
    MAX(CASE WHEN key = 'hp_target' THEN int_value ELSE NULL END) AS target
  FROM args
  JOIN slice USING (arg_set_id)
  WHERE name GLOB 'cpuhp(*'
  GROUP BY slice.id
),
grouping AS (
  -- Columns needed to create grouping of "islands", continuous sequences where
  -- the hotplug operation occurs on either AP or BP CPU. AP CPU is CPU being
  -- hotplugged out, defined by column hp_cpu, and BP CPU is the CPU that helps
  -- with hotplugging, defined by column cpu.
  SELECT
    ts,
    dur,
    cpu,
    hp_cpu,
    target,
    ROW_NUMBER() OVER (ORDER BY ts) AS row,
    ROW_NUMBER() OVER (PARTITION BY target ORDER BY ts) AS hp_enter_grouping,
    ROW_NUMBER() OVER (PARTITION BY cpu, hp_cpu ORDER BY ts) AS hp_exit_grouping
  FROM base
),
hp_enter AS (
  SELECT ts, hp_cpu
  -- LAG function to remove duplicates from hp_enter
  FROM (
    SELECT
      ts, cpu, hp_cpu, target,
      LAG(hp_cpu, 1, NULL) OVER (ORDER BY ts) as prev_hp_cpu
    FROM (
      -- Looks for first exit on the BP CPU to define power off state of CPU
      -- during hp_enter
      SELECT MIN(ts) as ts, cpu, hp_cpu, target
      FROM grouping
      WHERE target = (SELECT MIN(target) FROM base)
      GROUP BY (row-hp_enter_grouping)
    )
  )
  WHERE prev_hp_cpu != hp_cpu OR prev_hp_cpu IS NULL
),
hp_exit AS (
  SELECT ts, hp_cpu
  -- LAG function to remove duplicates from hp_exit
  FROM (
    SELECT
      ts, cpu, hp_cpu, target,
      LAG(hp_cpu, 1, NULL) OVER (ORDER BY ts) as prev_hp_cpu
    FROM (
      -- Looks for the last enter when HP occurs on the BP CPU to define power
      -- on state of CPU during hp_exit
      SELECT MAX(ts) as ts, dur, cpu, hp_cpu, target
      FROM grouping
      WHERE cpu != hp_cpu AND target = (SELECT MAX(target) FROM base)
      GROUP BY (row-hp_exit_grouping), target
    )
  )
  WHERE prev_hp_cpu != hp_cpu OR prev_hp_cpu IS NULL
)
SELECT
  -- Finds the enter/exit pair, defined by the first exit after an enter, and
  -- create a slice
  e.hp_cpu as cpu,
  e.ts,
  MIN(x.ts) - e.ts as dur
FROM hp_enter e
JOIN hp_exit x
ON e.hp_cpu = x.hp_cpu AND x.ts > e.ts
GROUP BY e.hp_cpu, e.ts;

-- Using the slices of offline cpu defined by _cpu_hotplug_offline fills all
-- gaps with online cpu slices. Also fill gaps from beginning of trace to end of
-- trace so that this table can be used by interval_intersect().
CREATE PERFETTO TABLE _gapless_hotplug_slices AS
WITH filled_gaps AS (
  -- First slice from trace_start() to first offline slice per CPU
  SELECT
    cpu,
    trace_start() AS ts,
    min(ts) - trace_start() AS dur,
    FALSE as offline
  FROM _cpu_hotplug_offline
  GROUP BY cpu
  UNION ALL
  -- All offline events
  SELECT
    cpu, ts, dur, TRUE as offline
  FROM _cpu_hotplug_offline
  UNION ALL
  -- Fills the gaps between offline slices and from last offline slice to
  -- trace_end() with online slices
  SELECT
    cpu,
    ts + dur as ts,
    LEAD(ts, 1, trace_end()) OVER (PARTITION BY cpu ORDER BY ts) - ts - dur as dur,
    FALSE as offline
  FROM _cpu_hotplug_offline
  UNION ALL
  -- Creates a single online slice spanning the entire trace for CPUs that are
  -- never offline. This is needed for interval_intersect() to not delete
  -- undefined time periods
  SELECT
    cpu,
    trace_start() as ts,
    trace_dur() as dur,
    FALSE as offline
  FROM _dev_cpu_policy_map
  WHERE cpu NOT IN (SELECT cpu FROM _cpu_hotplug_offline)
)
SELECT ts, dur, cpu, offline
FROM filled_gaps
ORDER BY cpu, ts;

-- Copies suspend state to each CPU defined, so that the suspend state can be
-- partitioned by cpu during interval_intersect()
CREATE PERFETTO TABLE _gapless_suspend_slices AS
SELECT cpu, ts, dur, IIF(power_state = 'suspended', True, False) as suspended
FROM _dev_cpu_policy_map
CROSS JOIN android_suspend_state;
