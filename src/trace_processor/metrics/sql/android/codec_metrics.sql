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
 -- TODO: Threads to trace are those listed
 -- below and used to get cpu utilization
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
  CAST(SUM(sched.dur) / 1e3 as INT64) AS cpu_time_us,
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
  CAST(SUM(sched.dur) / 1e3 as INT64) AS media_process_cpu_time_us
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

-- traces are collected using specific traits
-- in codec framework. These traits are mapped
-- to actual slice.name and then combined
-- with other tables to give out the total_cpu
-- and running_cpu time.
DROP TABLE IF EXISTS trace_trait_table;
CREATE TABLE trace_trait_table(
  trace_trait  varchar(100));
insert into trace_trait_table (trace_trait) values
  ('CCodec'),
  ('C2'),
  ('FrameDecoder');

-- map traits to slice strings.
-- any slice string containing '@' is
-- considered to indicate the same trace
-- with different information.
-- Hence those strings are delimited using '@'
-- and considered as part of single trace.
DROP VIEW IF EXISTS trace_string_view;
CREATE VIEW trace_string_view AS
SELECT
  case when instr(name,'@') > 0 then
    substr(name, 1, instr(name, '@') - 1)
  else name end
  as trace_string
FROM slice
JOIN trace_trait_table 
  WHERE name GLOB '*' || trace_trait || '*'
  GROUP BY trace_string;  

-- combine slice using thread_track
DROP VIEW IF EXISTS slice_with_utid;
CREATE VIEW slice_with_utid AS
SELECT
  ts,
  dur,
  upid,
  slice.name as slice_name,
  slice.id as slice_id, utid,
  thread.name as thread_name
FROM slice
JOIN thread_track ON thread_track.id = slice.track_id
JOIN thread USING (utid);

-- combine thread_track with thread_state info
DROP TABLE IF EXISTS slice_thread_state_breakdown;
CREATE VIRTUAL TABLE slice_thread_state_breakdown
USING SPAN_LEFT_JOIN(
  slice_with_utid PARTITIONED utid,
  thread_state PARTITIONED utid
);

-- get cpu_running_time for all the slices
-- of interest
DROP VIEW IF EXISTS slice_cpu_running;
CREATE VIEW slice_cpu_running AS
SELECT
  trace_string,
  sum(dur) as cpu_time,
  sum(case when state = 'Running' then dur else 0 end) as cpu_run_ns,
  thread_name,
  process.name as process_name
FROM slice_thread_state_breakdown
JOIN process using(upid)
JOIN trace_string_view where
  slice_name  glob '*' || trace_string || '*'
GROUP BY trace_string, thread_name, process_name;

-- generate proto for the trace
DROP VIEW IF EXISTS metrics_per_slice_type;
CREATE VIEW metrics_per_slice_type AS
SELECT
  process_name, 
  trace_string,
  AndroidCodecMetrics_TraceDetail(
    'thread_name', thread_name,
    'total_cpu_ns', CAST(cpu_time as INT64),
    'running_cpu_ns', CAST(cpu_run_ns as INT64)
  ) AS proto
FROM slice_cpu_running;

-- generating codec framework cpu metric
DROP VIEW IF EXISTS codec_metrics_output;
CREATE VIEW codec_metrics_output AS
SELECT AndroidCodecMetrics(
  'cpu_usage', (
    SELECT RepeatedField(
      AndroidCodecMetrics_CpuUsage(
        'process_name', process_name,
        'thread_name', thread_name,
        'total_cpu_us', CAST((cpu_time_us) as INT),
        'num_threads', num_threads,
        'core_data', core_type_proto_per_thread_name.proto
      )
    ) FROM codec_per_process_thread_cpu_use
      JOIN core_type_proto_per_thread_name using(thread_name)
  ),
  'trace', (
    SELECT RepeatedField (
      AndroidCodecMetrics_CodecTrace(
        'trace_string', trace_string,
        'process_name', process_name,
        'trace_detail', metrics_per_slice_type.proto
      )
    ) FROM metrics_per_slice_type
  )
);