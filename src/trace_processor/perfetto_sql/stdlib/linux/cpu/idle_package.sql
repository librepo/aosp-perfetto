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

-- Percentage counter information for perf_events cstate_pkg.
-- For each package state, report the incremental time spent in one state,
-- divided by time spent in all states, between two timestamps.
-- Note: Calculations assumes all available packages (except C0) have been
-- collected.
-- Note: Counters must be collected from one cpu.
CREATE PERFETTO TABLE linux_cstate_package (
  -- Timestamp.
  ts TIMESTAMP,
  -- The machine this residency is calculated for.
  machine_id LONG,
  -- State name.
  state STRING,
  -- Percentage of time this cpu spent in this state.
  idle_percentage DOUBLE,
  -- Incremental time spent in this state (residency), in microseconds.
  total_residency DOUBLE,
  -- Time this cpu spent in any state, in microseconds.
  time_slice LONG
) AS
WITH
  cpu_counts_per_machine AS (
    SELECT
      machine_id,
      count(1) AS cpu_count
    FROM cpu
    GROUP BY
      machine_id
  ),
  idle_states AS (
    SELECT
      c.ts,
      c.value,
      c.track_id,
      t.machine_id,
      t.name AS state
    FROM counter AS c
    JOIN track AS t
      ON c.track_id = t.id
    WHERE
      t.type = 'perf_counter' AND name GLOB 'cstate_pkg/*'
  ),
  residency_deltas AS (
    SELECT
      ts,
      state,
      idle_states.machine_id,
      track_id,
      (
        value - (
          lag(value) OVER (PARTITION BY track_id ORDER BY ts)
        )
      ) AS total_residency,
      (
        ts - lag(ts, 1) OVER (PARTITION BY track_id ORDER BY ts)
      ) AS time_slice
    FROM idle_states
  )
SELECT
  ts,
  machine_id,
  state,
  min(100, (
    total_residency / time_slice
  ) * 100) AS idle_percentage,
  total_residency,
  time_slice
FROM residency_deltas
WHERE
  time_slice IS NOT NULL
UNION ALL
-- Calculate c0 state by subtracting all other states from total time.
SELECT
  ts,
  machine_id,
  'cstate_pkg/c0-residency/' AS state,
  max(0, (
    (
      time_slice - sum(total_residency)
    ) / time_slice
  ) * 100) AS idle_percentage,
  max(0, time_slice - sum(total_residency)) AS total_residency,
  time_slice
FROM residency_deltas
WHERE
  time_slice IS NOT NULL
GROUP BY
  ts,
  machine_id;
