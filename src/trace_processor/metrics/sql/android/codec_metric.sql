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
insert into codec_threads values("MediaCodec_loop"),
                                ('CodecLooper');

-- attaching thread proto with media thread name
DROP VIEW IF EXISTS core_type_proto_per_thread_name;
CREATE VIEW core_type_proto_per_thread_name AS
SELECT 
thread.name as thread_name,
core_type_proto_per_thread.proto AS proto
FROM core_type_proto_per_thread
INNER JOIN thread using(utid)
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
INNER JOIN thread USING(utid)
INNER JOIN process USING(upid)
WHERE thread.name IN codec_threads
GROUP BY process.name, thread.name;

-- all process that has codec thread
DROP VIEW IF EXISTS android_codec_process;
CREATE VIEW android_codec_process AS
SELECT
  upid,
  process.name as process_name
FROM sched 
INNER JOIN thread using(utid)
INNER JOIN process using(upid)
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
INNER JOIN thread using(utid)
INNER JOIN android_codec_process using(upid)
GROUP BY process_name;

-- joining total process with media thread table
DROP VIEW IF EXISTS codec_per_process_thread_cpu_use;
CREATE VIEW codec_per_process_thread_cpu_use AS
SELECT
  *
FROM codec_total_per_process_cpu_use
JOIN codec_per_thread_cpu_use using(process_name);

DROP VIEW IF EXISTS codec_trace;
CREATE VIEW codec_trace AS
SELECT
  name,
  ts,
  CAST(dur as INT64) as dur_ns
FROM slice 
WHERE name LIKE 'CCodec%' OR '%MediaCodec%';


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
        'dur', dur_ns
      )
    ) FROM codec_trace
  )
);