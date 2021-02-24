--
-- Copyright 2020 The Android Open Source Project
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

SELECT RUN_METRIC('android/android_cpu_agg.sql');
SELECT RUN_METRIC('android/android_startup_launches.sql');

DROP VIEW IF EXISTS launch_threads_with_timespans;
CREATE VIEW launch_threads_with_timespans AS
SELECT
  launches.id AS id,
  launch_processes.upid AS upid,
  thread.utid AS utid,
  launches.ts AS ts,
  launches.ts_end as ts_end
FROM launches
INNER JOIN launch_processes on launches.id = launch_processes.launch_id
INNER JOIN thread USING(upid);

-- Filter cpu_freq_sched_per_thread to only contain relevant slices.
DROP VIEW IF EXISTS launch_filtered_cpu_freq_sched_per_thread;
CREATE VIEW launch_filtered_cpu_freq_sched_per_thread AS
SELECT
  cpu_freq_sched_per_thread.ts AS ts,
  MIN(cpu_freq_sched_per_thread.ts_end, launch_threads_with_timespans.ts_end) - cpu_freq_sched_per_thread.ts AS dur,
  cpu_freq_sched_per_thread.cpu AS cpu,
  cpu_freq_sched_per_thread.id AS id,
  cpu_freq_sched_per_thread.type AS type,
  cpu_freq_sched_per_thread.utid AS utid,
  cpu_freq_sched_per_thread.end_state AS end_state,
  cpu_freq_sched_per_thread.priority AS priority,
  MIN(cpu_freq_sched_per_thread.ts_end, launch_threads_with_timespans.ts_end) AS ts_end,
  cpu_freq_sched_per_thread.freq_khz AS freq_khz
FROM cpu_freq_sched_per_thread
INNER JOIN launch_threads_with_timespans
WHERE cpu_freq_sched_per_thread.ts >= launch_threads_with_timespans.ts AND cpu_freq_sched_per_thread.ts < launch_threads_with_timespans.ts_end;

-- Generate per_core stats on the filtered data.
SELECT RUN_METRIC('android/android_cpu_raw_metrics_per_core.sql',
  'input_table', 'launch_filtered_cpu_freq_sched_per_thread',
  'output_table', 'launch_filtered_metrics_per_core');


