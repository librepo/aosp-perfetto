--
-- Copyright 2019 The Android Open Source Project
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
--

-- Create all the views used to generate the Android Cpu metrics proto.
SELECT RUN_METRIC('android/android_cpu_agg.sql');

CREATE VIEW core_layout_mapping AS
SELECT 
  CASE
    WHEN (
      str_value LIKE '%flame%' OR
      str_value LIKE '%coral%'
    ) THEN 'big_little_bigger'
    WHEN (
      str_value LIKE '%taimen%' OR
      str_value LIKE '%walleye%' OR
      str_value LIKE '%bonito%' OR
      str_value LIKE '%sargo%' OR
      str_value LIKE '%blueline%' OR
      str_value LIKE '%crosshatch%'
    ) THEN 'big_little'
    ELSE 'unknown'
  END AS layout
FROM metadata
WHERE name = 'android_build_fingerprint';

CREATE TABLE core_layout_type AS
SELECT *
FROM (
  SELECT layout from core_layout_mapping
  UNION
  SELECT 'unknown'
)
LIMIT 1;

CREATE TABLE raw_metrics_per_core AS
SELECT
  utid,
  cpu,
  (
    SELECT
      CASE
        WHEN layout = 'big_little_bigger' AND cpu < 4 THEN 'little'
        WHEN layout = 'big_little_bigger' AND cpu < 7 THEN 'big'
        WHEN layout = 'big_little_bigger' AND cpu = 7 THEN 'bigger'
        WHEN layout = 'big_little' AND cpu < 4 THEN 'little'
        WHEN layout = 'big_little' AND cpu < 8 THEN 'big'
        ELSE 'unknown'
      END
    FROM core_layout_type
  ) AS core_type,
  CAST(SUM(dur * freq) AS INT) AS cycles,
  CAST(SUM(dur * freq / 1000000) AS INT) AS mcycles,
  CAST(SUM(dur) AS INT) AS runtime_ns,
  CAST(MIN(freq) AS INT) AS min_freq_khz,
  CAST(MAX(freq) AS INT) AS max_freq_khz,
  CAST((SUM(dur * freq) / SUM(dur)) AS INT) AS avg_freq_khz
FROM cpu_freq_sched_per_thread
GROUP BY utid, cpu;

CREATE VIEW metrics_per_core AS
SELECT
  utid,
  AndroidCpuMetric_CoreData(
    'id', cpu,
    'metrics', AndroidCpuMetric_Metrics(
      'mcycles', mcycles,
      'runtime_ns', runtime_ns,
      'min_freq_khz', min_freq_khz,
      'max_freq_khz', max_freq_khz,
      'avg_freq_khz', avg_freq_khz
    )
  ) AS data
FROM raw_metrics_per_core;

CREATE VIEW metrics_per_core_type AS
SELECT
  utid,
  AndroidCpuMetric_CoreTypeData(
    'type', core_type,
    'metrics', AndroidCpuMetric_Metrics(
      'mcycles', SUM(mcycles),
      'runtime_ns', SUM(runtime_ns),
      'min_freq_khz', MIN(min_freq_khz),
      'max_freq_khz', MAX(max_freq_khz),
      'avg_freq_khz', (SUM(cycles) / SUM(runtime_ns))
    )
  ) AS data
FROM raw_metrics_per_core
GROUP BY utid, core_type;

CREATE VIEW metrics_per_thread AS
SELECT
  utid,
  upid,
  AndroidCpuMetric_Thread(
    'name', thread.name,
    'metrics', AndroidCpuMetric_Metrics(
      'mcycles', SUM(mcycles),
      'runtime_ns', SUM(runtime_ns),
      'min_freq_khz', MIN(min_freq_khz),
      'max_freq_khz', MAX(max_freq_khz),
      'avg_freq_khz', (SUM(cycles) / SUM(runtime_ns))
    ),
    'core', RepeatedField(metrics_per_core.data),
    'core_type', RepeatedField(metrics_per_core_type.data)
  ) as data
FROM thread
LEFT JOIN raw_metrics_per_core USING(utid)
LEFT JOIN metrics_per_core USING (utid)
LEFT JOIN metrics_per_core_type USING (utid)
GROUP BY utid;

CREATE VIEW metrics_per_process AS
SELECT
  AndroidCpuMetric_Process(
    'name', process.name,
    'metrics', AndroidCpuMetric_Metrics(
      'mcycles', SUM(mcycles),
      'runtime_ns', SUM(runtime_ns),
      'min_freq_khz', MIN(min_freq_khz),
      'max_freq_khz', MAX(max_freq_khz),
      'avg_freq_khz', (SUM(cycles) / SUM(runtime_ns))
    ),
    'threads', RepeatedField(metrics_per_thread.data)
  ) as data
FROM process
JOIN metrics_per_thread USING (upid)
JOIN raw_metrics_per_core USING (utid)
GROUP BY upid;

CREATE VIEW android_cpu_output AS
SELECT AndroidCpuMetric(
  'process_info', (
    SELECT RepeatedField(data) FROM metrics_per_process
  )
);
