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

CREATE VIEW trace_cpu_view AS
SELECT CpuInfo(
       'id', CAST(cpu_id AS INTEGER),
       'avg_freq', SUM(freq * dur/1e9) / SUM(dur/1e9),
       'duration', SUM(dur/1e9),
       'min_freq', MIN(freq),
       'max_freq', MAX(freq)) AS cpu_info_trace
FROM cpu_avg_freq
GROUP BY cpu_id;

CREATE TABLE cpu_per_process_id AS
WITH RECURSIVE upid AS (SELECT DISTINCT(upid) FROM cpu_per_process UNION SELECT upid FROM cpu_per_process)
SELECT proc_name, upid, RepeatedField(CpuInfo('id', cpu, 'duration', duration)) AS cpu_proto
FROM cpu_per_process
GROUP BY upid;

CREATE VIEW cpu_per_thread AS
SELECT utid,
       cpu,
       SUM(duration) as duration,
       MIN(freq) AS min_freq,
       MAX(freq) AS max_freq,
       SUM(duration * freq) / SUM(duration) AS avg_frequency,
       upid,
       process_name,
       thread_name
FROM (SELECT (MIN(cpu_avg_freq.end_ts, thread_sched.ts_end) - MAX(cpu_avg_freq.start_ts, thread_sched.ts))/1e9 AS duration,
     	     freq,
	     thread_sched.cpu as cpu,
	     utid,
	     upid,
	     process_name,
	     thread_name
      FROM cpu_avg_freq JOIN thread_sched ON(cpu_avg_freq.cpu_id = thread_sched.cpu)
      WHERE cpu_avg_freq.start_ts < thread_sched.ts_end AND cpu_avg_freq.end_ts > thread_sched.ts
      )
GROUP BY utid, cpu;

CREATE TABLE agg_by_thread AS
WITH RECURSIVE utid AS (SELECT DISTINCT utid FROM cpu_per_thread UNION ALL SELECT utid FROM cpu_per_thread)
SELECT utid, upid, thread_name, cpu, RepeatedField(CpuInfo(
       'id', cpu,
       'avg_freq', avg_frequency,
       'duration', duration,
       'min_freq', min_freq,
       'max_freq', max_freq)) AS thread_proto_cpu
FROM cpu_per_thread
GROUP BY utid;

CREATE TABLE thread_names AS
WITH RECURSIVE upid AS (SELECT DISTINCT(upid) FROM process UNION ALL SELECT upid FROM thread)
SELECT upid, RepeatedField(Thread('name', thread_name, 'cpu', thread_proto_cpu)) AS thread_proto
FROM agg_by_thread
GROUP BY upid;

CREATE VIEW process_cpu_and_thread_view AS
SELECT Process(
       'name', proc_name,
       'id', upid,
       'threads', thread_proto, 'cpu', cpu_proto) AS cpu_info_process
FROM thread_names
JOIN cpu_per_process_id
USING(upid)
GROUP BY upid;


CREATE VIEW android_cpu_output AS
SELECT AndroidCpuMetric(
	'total_cpu', (SELECT RepeatedField(cpu_info_trace) FROM trace_cpu_view), 'process_info', (SELECT RepeatedField(cpu_info_process) FROM process_cpu_and_thread_view));
