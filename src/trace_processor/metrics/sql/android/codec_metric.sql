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
--

SELECT RUN_METRIC('android/android_cpu.sql');

DROP TABLE IF EXISTS codec_threads;
CREATE TABLE codec_threads(
  thread_name  varchar(100));
insert into codec_threads values('MediaCodec_loop'),
                                ('CodecLooper');

-- attaching thread proto with media thread name
DROP VIEW IF EXISTS core_type_proto_per_thread_name;
CREATE VIEW core_type_proto_per_thread_name AS
SELECT
  thread.name as thread_name,
  core_type_proto_per_thread.proto AS proto
FROM core_type_proto_per_thread
JOIN thread using(utid)
WHERE thread.name IN codec_threads
GROUP BY thread.name;

-- aggregate all cpu the codec threads
DROP VIEW IF EXISTS codec_per_thread_cpu_use;
CREATE VIEW codec_per_thread_cpu_use AS
SELECT
  upid,
  process.name AS process_name,
  thread.name AS thread_name,
  CAST(SUM(sched.dur) / 1e6 as INT64) AS cpu_time_ms,
  COUNT(DISTINCT utid) AS num_threads
FROM sched
JOIN thread USING(utid)
JOIN process USING(upid)
WHERE thread.name IN codec_threads
GROUP BY process.name, thread.name;

-- all process that has codec thread
DROP VIEW IF EXISTS android_codec_process;
CREATE VIEW android_codec_process AS
SELECT
  upid,
  process.name as process_name
FROM sched
JOIN thread using(utid)
JOIN process using(upid)
WHERE thread.name IN codec_threads
GROUP BY process_name;

-- total cpu for a process
DROP VIEW IF EXISTS codec_total_per_process_cpu_use;
CREATE VIEW codec_total_per_process_cpu_use AS
SELECT
  upid,
  process_name,
  CAST(SUM(sched.dur) / 1e6 as INT64) AS media_process_cpu_time_ms
FROM sched
JOIN thread using(utid)
JOIN android_codec_process using(upid)
GROUP BY process_name;

-- joining total process with media thread table
DROP VIEW IF EXISTS codec_per_process_thread_cpu_use;
CREATE VIEW codec_per_process_thread_cpu_use AS
SELECT
  *
FROM codec_total_per_process_cpu_use
JOIN codec_per_thread_cpu_use using(process_name);

-- traces are seperated out with their names
-- 'ts=' is used as a delimitor for constant
-- string and variable string. The traces are
-- grouped together to see their duration
-- and frequency; this shows the buffer flow gaps
DROP VIEW IF EXISTS codec_trace;
CREATE VIEW codec_trace AS
SELECT
  name,
  ts,
  ts - LAG(ts) OVER (
    PARTITION BY substr(name, 1, instr(name,'ts='))
    ORDER BY ts) AS diff,
  CAST(dur as INT64) as dur_ns,
  CAST(substr(name, instr(name,'ts=') + 3) AS INT64) as media_time
FROM slice
WHERE name GLOB 'MediaCodec*' OR name GLOB '*CCodec*'
ORDER BY substr(name, 1, instr(name,'ts=')), ts;


-- generating codec framework cpu metric
DROP VIEW IF EXISTS codec_metric_output;
CREATE VIEW codec_metric_output AS
SELECT AndroidCodecMetric(
  'cpu_usage', (
    SELECT RepeatedField(
      AndroidCodecMetric_CpuUsage(
        'process_name', process_name,
        'thread_name', thread_name,
        'cpu_usage_percent', CAST((cpu_time_ms * 100) / media_process_cpu_time_ms as INT),
        'num_threads', num_threads,
        'core_data', core_type_proto_per_thread_name.proto
      )
    ) FROM codec_per_process_thread_cpu_use
      JOIN core_type_proto_per_thread_name using(thread_name)
  ),
  'trace', (
    SELECT RepeatedField (
      AndroidCodecMetric_CodecTrace(
        'str', name,
        'media_time', media_time,
        'ts', ts,
        'dur', dur_ns,
        'diff', diff
      )
    ) FROM codec_trace
  )
);