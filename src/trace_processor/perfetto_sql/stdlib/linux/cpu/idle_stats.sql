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

INCLUDE PERFETTO MODULE linux.cpu.idle;
INCLUDE PERFETTO MODULE linux.cpu.frequency;

CREATE PERFETTO VIEW _freq_counters_for_sp_jn AS
SELECT ts, dur, cpu
FROM cpu_frequency_counters;

CREATE PERFETTO VIEW _idle_counters_for_sp_jn AS
SELECT ts, dur, cpu, idle
FROM cpu_idle_counters;

-- Combined cpu freq & idle counter
CREATE VIRTUAL TABLE _freq_idle_counters
USING SPAN_JOIN(
  _freq_counters_for_sp_jn PARTITIONED cpu,
  _idle_counters_for_sp_jn PARTITIONED cpu
);

-- Aggregates cpu idle statistics per core.
CREATE PERFETTO TABLE cpu_idle_stats(
  -- CPU core number.
  cpu INT,
  -- CPU idle state (C-states).
  state INT,
  -- The count of entering idle state.
  count INT,
  -- Total CPU core idle state duration in nanoseconds.
  dur INT,
  -- Average CPU core idle state duration in nanoseconds.
  avg_dur INT,
  -- Idle state percentage of non suspend time (C-states + P-states).
  idle_percent FLOAT
)
AS
WITH total AS (
  SELECT
    cpu,
    sum(dur) AS dur
  FROM _freq_idle_counters
  GROUP BY cpu
)
SELECT
  cpu,
  (idle + 1) AS state,
  COUNT(idle) AS count,
  SUM(dur) AS dur,
  SUM(dur) / COUNT(idle) AS avg_dur,
  SUM(dur) * 100.0 / (SELECT dur FROM total t WHERE t.cpu = ific.cpu) AS idle_percent
FROM _freq_idle_counters ific
WHERE idle >= 0
GROUP BY cpu, idle;
