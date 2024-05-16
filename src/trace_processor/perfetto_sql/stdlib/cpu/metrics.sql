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

INCLUDE PERFETTO MODULE cpu.freq;
INCLUDE PERFETTO MODULE cpu.size;

CREATE PERFETTO VIEW _cpu_freq_for_metrics AS
SELECT
    id,
    ts,
    dur,
    cpu,
    freq
FROM cpu_freq_counters;

CREATE PERFETTO VIEW _sched_without_id AS
SELECT ts, dur, utid, cpu
FROM sched
WHERE utid != 0 AND dur != -1;

CREATE VIRTUAL TABLE _cpu_freq_per_thread
USING SPAN_LEFT_JOIN(
    _sched_without_id PARTITIONED cpu,
    _cpu_freq_for_metrics PARTITIONED cpu);

CREATE PERFETTO TABLE _cpu_freq_per_thread_materialized
AS SELECT * FROM _cpu_freq_per_thread;

-- Aggregated CPU statistics for runtime of each thread on a CPU.
CREATE PERFETTO TABLE cpu_metrics(
  -- The id of CPU
  cpu INT,
  -- Unique thread id
  utid INT,
  -- Sum of CPU millicycles
  millicycles INT,
  -- Sum of CPU megacycles
  mcycles INT,
  -- Total runtime duration
  runtime INT,
  -- Minimum CPU frequency in kHz
  min_freq INT,
  -- Maximum CPU frequency in kHz
  max_freq INT,
  -- Average CPU frequency in kHz
  avg_freq INT
) AS
SELECT
  cpu,
  utid,
  -- We divide by 1e3 here as dur is in ns and freq in khz. In total
  -- this means we need to divide the duration by 1e9 and multiply the
  -- frequency by 1e3 then multiply again by 1e3 to get millicycles
  -- i.e. divide by 1e3 in total.
  -- We use millicycles as we want to preserve this level of precision
  -- for future calculations.
  cast_int!(SUM(dur * freq) / 1000) AS millicycles,
  cast_int!(SUM(dur * freq) / 1000 / 1e9) AS mcycles,
  SUM(dur) AS runtime,
  MIN(freq) AS min_freq,
  MAX(freq) AS max_freq,
  -- We choose to work in micros space in both the numerator and
  -- denominator as this gives us good enough precision without risking
  -- overflows.
  cast_int!(SUM((dur * freq) / 1000) / SUM(dur / 1000)) AS avg_freq
FROM _cpu_freq_per_thread_materialized
GROUP BY utid, cpu;

-- Aggregated CPU statistics for each CPU.
CREATE PERFETTO TABLE cpu_metrics_per_cpu(
  -- The id of CPU
  cpu INT,
  -- CPU type
  cpu_type STRING,
  -- Sum of CPU millicycles
  millicycles INT,
  -- Sum of CPU megacycles
  mcycles INT,
  -- Total runtime of all threads running on CPU
  runtime INT,
  -- Minimum CPU frequency in kHz
  min_freq INT,
  -- Maximum CPU frequency in kHz
  max_freq INT,
  -- Average CPU frequency in kHz
  avg_freq INT
) AS
SELECT
  cpu,
  cpu_guess_core_type(cpu) AS cpu_type,
  cast_int!(SUM(dur * freq) / 1000) AS millicycles,
  cast_int!(SUM(dur * freq) / 1000 / 1e9) AS mcycles,
  SUM(dur) AS runtime,
  MIN(freq) AS min_freq,
  MAX(freq) AS max_freq,
  cast_int!(SUM((dur * freq) / 1000) / SUM(dur / 1000)) AS avg_freq
FROM _cpu_freq_per_thread_materialized
GROUP BY cpu;

-- Aggregated CPU statistics for each thread.
CREATE PERFETTO TABLE cpu_metrics_per_thread(
  -- Unique thread id
  utid INT,
  -- Sum of CPU millicycles
  millicycles INT,
  -- Sum of CPU megacycles
  mcycles INT,
  -- Total runtime duration
  runtime INT,
  -- Minimum CPU frequency in kHz
  min_freq INT,
  -- Maximum CPU frequency in kHz
  max_freq INT,
  -- Average CPU frequency in kHz
  avg_freq INT
) AS
SELECT
  utid,
  cast_int!(SUM(dur * freq) / 1000) AS millicycles,
  cast_int!(SUM(dur * freq) / 1000 / 1e9) AS mcycles,
  SUM(dur) AS runtime,
  MIN(freq) AS min_freq,
  MAX(freq) AS max_freq,
  cast_int!(SUM((dur * freq) / 1000) / SUM(dur / 1000)) AS avg_freq
FROM _cpu_freq_per_thread_materialized
GROUP BY utid;

-- Aggregated CPU statistics for each process.
CREATE PERFETTO TABLE cpu_metrics_per_process(
  -- Unique process id
  upid INT,
  -- Sum of CPU millicycles
  millicycles INT,
  -- Sum of CPU megacycles
  mcycles INT,
  -- Total runtime duration
  runtime INT,
  -- Minimum CPU frequency in kHz
  min_freq INT,
  -- Maximum CPU frequency in kHz
  max_freq INT,
  -- Average CPU frequency in kHz
  avg_freq INT
) AS
WITH threads AS (
  SELECT upid, utid FROM thread
)
SELECT
  upid,
  cast_int!(SUM(dur * freq) / 1000) AS millicycles,
  cast_int!(SUM(dur * freq) / 1000 / 1e9) AS mcycles,
  SUM(dur) AS runtime,
  MIN(freq) AS min_freq,
  MAX(freq) AS max_freq,
  cast_int!(SUM((dur * freq) / 1000) / SUM(dur / 1000)) AS avg_freq
FROM _cpu_freq_per_thread_materialized
JOIN threads USING (utid)
GROUP BY upid;