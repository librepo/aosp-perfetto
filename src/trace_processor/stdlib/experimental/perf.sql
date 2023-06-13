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

DROP VIEW IF EXISTS experimental_perf_thread_counter_track;

CREATE VIEW experimental_perf_thread_counter_track
AS
WITH
  base_track AS (
    SELECT
      t.name AS counter_name,
      perf_session_id,
      utid,
      FALSE AS is_derived
    FROM perf_sample AS s, perf_counter_track AS t
    USING (perf_session_id, cpu)
    GROUP BY perf_session_id, utid, t.name
  ),
  derived_counter_names(counter_name) AS (
    VALUES('avg_ipc'), ('avg_raw_inst_retired_per_sec'), ('avg_clock_frequency')
  ),
  derived_track_base AS (
    SELECT DISTINCT perf_session_id, utid FROM base_track
  ),
  derived_track AS (
    SELECT
      counter_name,
      perf_session_id,
      utid,
      TRUE AS is_derived
    FROM derived_track_base, derived_counter_names
  ),
  track AS (
    SELECT * FROM base_track
    UNION ALL
    SELECT * FROM derived_track
  )
SELECT
  ROW_NUMBER()
    OVER (ORDER BY perf_session_id, utid, counter_name) AS exp_track_id,
  *
FROM track;

DROP VIEW IF EXISTS experimental_perf_thread_counter;

CREATE VIEW experimental_perf_thread_counter
AS
WITH
  new_track AS (
    SELECT exp_track_id, perf_session_id, utid, counter_name AS name
    FROM experimental_perf_thread_counter_track
    WHERE NOT is_derived
  ),
  counter_base AS (
    SELECT ts, value, exp_track_id, cpu, s.id AS sample_id
    FROM counter AS c, perf_counter_track AS t
    ON c.track_id = t.id,
    perf_sample AS s USING (perf_session_id, cpu, ts),
    new_track USING (perf_session_id, utid, name)
  ),
  counter_delta AS (
    SELECT
      ts,
      exp_track_id,
      cpu,
      sample_id,
      value - COALESCE(
        LAG(value) OVER (PARTITION BY exp_track_id, cpu ORDER BY ts ASC), 0)
        AS delta
    FROM counter_base
  )
SELECT
  ts,
  exp_track_id,
  sample_id,
  SUM(delta) OVER (PARTITION BY exp_track_id ORDER BY ts ASC) AS value
FROM counter_delta;

DROP VIEW IF EXISTS experimental_perf_thread_counter_slice;

CREATE VIEW experimental_perf_thread_counter_slice
AS
WITH
  thread_counter AS (
    SELECT
      *,
      LEAD(value)
        OVER (PARTITION BY exp_track_id ORDER BY ts ASC) AS next_value,
      LEAD(ts)
        OVER (PARTITION BY exp_track_id ORDER BY ts ASC) AS next_ts
    FROM
      experimental_perf_thread_counter
  ),
  counter_slice AS (
    SELECT
      ts,
      exp_track_id,
      sample_id,
      next_ts - ts AS dur,
      next_value - value AS value
    FROM thread_counter
    WHERE dur IS NOT NULL
  ),
  sample_slice_base AS (
    SELECT
      s.*,
      s.id AS sample_id,
      t.exp_track_id,
      t.counter_name,
      LEAD(ts)
        OVER (PARTITION BY exp_track_id ORDER BY ts ASC) AS next_ts
    FROM perf_sample AS s, experimental_perf_thread_counter_track AS t
    USING (perf_session_id, utid)
    WHERE t.is_derived
  ),
  sample_slice AS (
    SELECT
      sample_id,
      ts,
      next_ts - ts AS dur,
      exp_track_id,
      counter_name
    FROM sample_slice_base
    WHERE dur IS NOT NULL
  ),
  pivot_input AS (
    SELECT
      s.*,
      counter_name
    FROM counter_slice AS s, experimental_perf_thread_counter_track
    USING (exp_track_id)
    WHERE dur IS NOT NULL
  ),
  pivot AS (
    SELECT *
    FROM
      (
        SELECT sample_id, value AS raw_inst_retired
        FROM pivot_input
        WHERE counter_name = 'raw-inst-retired'
      )
    JOIN
      (
        SELECT sample_id, value AS raw_inst_spec
        FROM pivot_input
        WHERE counter_name = 'raw-inst-spec'
      )
      USING (sample_id)
    JOIN
      (
        SELECT sample_id, value AS cpu_cycles
        FROM pivot_input
        WHERE counter_name = 'cpu-cycles'
      )
      USING (sample_id)
    JOIN
      (
        SELECT sample_id, value AS task_clock
        FROM pivot_input
        WHERE counter_name = 'task-clock'
      )
      USING (sample_id)
  ),
  derived_counter AS (
    SELECT
      sample_id,
      raw_inst_retired / cpu_cycles AS avg_ipc,
      (raw_inst_retired) / (task_clock / 1e9) AS avg_raw_inst_retired_per_sec,
      cpu_cycles / (task_clock / 1e9) AS avg_clock_frequency
    FROM pivot
  ),
  unpivot_base AS (
    SELECT
      *
    FROM derived_counter, sample_slice
    USING (sample_id)
  ),
  unpivot AS (
    SELECT *, avg_ipc AS value
    FROM unpivot_base
    WHERE counter_name = 'avg_ipc'
    UNION ALL
    SELECT *, avg_raw_inst_retired_per_sec AS value
    FROM unpivot_base
    WHERE counter_name = 'avg_raw_inst_retired_per_sec'
    UNION ALL
    SELECT *, avg_clock_frequency AS value
    FROM unpivot_base
    WHERE counter_name = 'avg_clock_frequency'
  ),
  derived_counter_slice AS (
    SELECT
      ts,
      exp_track_id,
      sample_id,
      dur,
      value
    FROM unpivot
  )
SELECT * FROM counter_slice
UNION ALL
SELECT * FROM derived_counter_slice;
