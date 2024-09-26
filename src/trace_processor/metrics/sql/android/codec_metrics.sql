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

INCLUDE PERFETTO MODULE linux.cpu.utilization.thread;
INCLUDE PERFETTO MODULE linux.cpu.utilization.slice;
INCLUDE PERFETTO MODULE slices.with_context;

SELECT RUN_METRIC('android/android_cpu.sql');
SELECT RUN_METRIC('android/power_drain_in_watts.sql');

-- Attaching thread proto with media thread name
DROP VIEW IF EXISTS core_type_proto_per_thread_name;
CREATE PERFETTO VIEW core_type_proto_per_thread_name AS
SELECT
utid,
thread.name AS thread_name,
core_type_proto_per_thread.proto AS proto
FROM core_type_proto_per_thread
JOIN thread using(utid)
WHERE thread.name = 'MediaCodec_loop' OR
      thread.name = 'CodecLooper'
GROUP BY thread.name;

-- All process that has codec thread
DROP VIEW IF EXISTS android_codec_process;
CREATE PERFETTO VIEW android_codec_process AS
SELECT
  utid,
  upid,
  process.name AS process_name
FROM thread
JOIN process using(upid)
WHERE thread.name = 'MediaCodec_loop' OR
      thread.name = 'CodecLooper'
GROUP BY process_name, thread.name;

-- Getting cpu cycles for the threads
DROP VIEW IF EXISTS cpu_cycles_runtime;
CREATE PERFETTO VIEW cpu_cycles_runtime AS
SELECT
  utid,
  megacycles,
  runtime,
  proto,
  process_name,
  thread_name
FROM android_codec_process
JOIN cpu_cycles_per_thread using(utid)
JOIN core_type_proto_per_thread_name using(utid);

-- Traces are collected using specific traits in codec framework. These traits
-- are mapped to actual names of slices and then combined with other tables to
-- give out the total_cpu and cpu_running time.

-- Utility function to trim codec trace string: extract the string demilited
-- by the limiter.
CREATE OR REPLACE PERFETTO FUNCTION extract_codec_string(slice_name STRING, limiter STRING)
RETURNS STRING AS
SELECT CASE
  -- Delimit with the first occurrence
  WHEN instr($slice_name, $limiter) > 0
  THEN substr($slice_name, 1, instr($slice_name, $limiter) - 1)
  ELSE $slice_name
END;

-- Traits strings from codec framework
DROP TABLE IF EXISTS trace_trait_table;
CREATE TABLE trace_trait_table(trace_trait TEXT UNIQUE);
INSERT INTO trace_trait_table VALUES
  ('MediaCodec::'),
  ('CCodec::'),
  ('CCodecBufferChannel::'),
  ('C2PooledBlockPool::'),
  ('C2hal::'),
  ('ACodec::'),
  ('FrameDecoder::');

-- Maps traits to slice strings. Any string with '@' is considered to indicate
-- the same trace with different information.Hence those strings are delimited
-- using '@' and considered as part of single slice.
DROP VIEW IF EXISTS __codec_slices;
CREATE PERFETTO VIEW __codec_slices AS
SELECT DISTINCT
  extract_codec_string(name, '@') AS codec_string,
  slice.id AS sid,
  slice.name AS sname
  FROM slice
JOIN trace_trait_table ON slice.name glob  '*' || trace_trait || '*';

DROP VIEW IF EXISTS _codec_slices;
CREATE PERFETTO VIEW _codec_slices AS
SELECT DISTINCT codec_string,
  ROW_NUMBER() OVER() AS codec_slice_idx
FROM __codec_slices
GROUP BY codec_string;

-- View to hold slice ids(sid) and the assigned slice ids for codec slices.
DROP VIEW IF EXISTS codec_slices;
CREATE PERFETTO VIEW codec_slices AS
SELECT 
  codec_slice_idx,
  a.codec_string,
  sid
FROM __codec_slices a
JOIN _codec_slices b USING(codec_string);

-- Combine slice and thread slices info
DROP VIEW IF EXISTS thread_slices_filtered_with_codec_slice_id;
CREATE PERFETTO VIEW thread_slices_filtered_with_codec_slice_id AS
SELECT
  codec_slice_idx,
  codec_string,
  sid,
  ts,
  dur,
  utid,
  thread_name,
  process_name
FROM codec_slices
JOIN thread_slice ON(sid = id);


-- Combine with thread_slice and thread_state info
DROP TABLE IF EXISTS codec_slice_thread_state_breakdown;
CREATE VIRTUAL TABLE codec_slice_thread_state_breakdown
USING SPAN_LEFT_JOIN(
  thread_slices_filtered_with_codec_slice_id PARTITIONED utid,
  thread_state PARTITIONED utid
);

-- Combine slice with thread breakdown with running info
DROP VIEW IF EXISTS codec_slice_cpu_running;
CREATE PERFETTO VIEW codec_slice_cpu_running AS
SELECT
  codec_string,
  MIN(ts) AS ts,
  MAX(ts + dur) AS max_ts,
  SUM(dur) AS dur,
  SUM(case when state = 'Running' then dur else 0 end) AS cpu_run_ns,
  SUM(megacycles) AS cpu_cycles,
  a.thread_name,
  a.process_name
FROM codec_slice_thread_state_breakdown a
JOIN cpu_cycles_per_thread_slice b ON(sid = b.id)
WHERE codec_slice_idx IN (SELECT codec_slice_idx FROM codec_slices)
GROUP BY codec_slice_idx, a.thread_name, a.process_name;

-- POWER consumed for the during of codec use.
-- Create a map for the distinct power names.
DROP TABLE IF EXISTS power_rail_name_mapping;
CREATE PERFETTO TABLE power_rail_name_mapping AS
SELECT DISTINCT name,
  ROW_NUMBER() OVER() AS idx
FROM drain_in_watts GROUP by name;

-- Extract power data for the codec running duration.
DROP VIEW IF EXISTS mapped_drain_in_watts;
CREATE PERFETTO VIEW mapped_drain_in_watts AS
SELECT d.name, ts, dur, drain_w, idx
FROM drain_in_watts d
JOIN power_rail_name_mapping p ON (d.name = p.name)
WHERE ts >= (SELECT MIN(ts) FROM codec_slice_cpu_running WHERE codec_string glob '*' || "CCodecBufferChannel::queue" || '*')
  AND ts <= (SELECT MAX(max_ts) FROM codec_slice_cpu_running WHERE codec_string glob '*' || "CCodecBufferChannel::onWorkDone" || '*');

-- Get the total energy for the time of run.
CREATE OR REPLACE PERFETTO FUNCTION get_total_energy()
RETURNS DOUBLE AS
SELECT  CAST(SUM((dur * drain_w) / 1e9) AS DOUBLE) AS total_drain
FROM mapped_drain_in_watts;

-- Get the subssytem based power breakdown
DROP VIEW IF EXISTS mapped_drain_in_watts_with_subsystem;
CREATE PERFETTO VIEW mapped_drain_in_watts_with_subsystem AS
SELECT
  SUM((dur * drain_w) / 1e9) AS joules,
  idx,
  subsystem,
  SUM(dur / 1000) as total_dur_us
FROM mapped_drain_in_watts
JOIN power_counters USING(name)
GROUP BY subsystem;

-- Generate proto for the trace
DROP VIEW IF EXISTS metrics_per_slice_type;
CREATE PERFETTO VIEW metrics_per_slice_type AS
SELECT
  process_name,
  codec_string,
  AndroidCodecMetrics_Detail(
    'thread_name', thread_name,
    'total_cpu_ns', CAST(dur AS INT64),
    'running_cpu_ns', CAST(cpu_run_ns AS INT64),
    'cpu_cycles', CAST(cpu_cycles AS INT64)
  ) AS proto
FROM codec_slice_cpu_running;

-- Generating codec framework cpu metric
DROP VIEW IF EXISTS codec_metrics_output;
CREATE PERFETTO VIEW codec_metrics_output AS
SELECT AndroidCodecMetrics(
  'cpu_usage', (
    SELECT RepeatedField(
      AndroidCodecMetrics_CpuUsage(
        'process_name', process_name,
        'thread_name', thread_name,
        'thread_cpu_ns', CAST((runtime) AS INT64),
        'core_data', proto
      )
    ) FROM cpu_cycles_runtime
  ),
  'codec_function', (
    SELECT RepeatedField (
      AndroidCodecMetrics_CodecFunction(
        'codec_string', codec_string,
        'process_name', process_name,
        'detail', metrics_per_slice_type.proto
      )
    ) FROM metrics_per_slice_type
  ),
  'energy_usage', 
    AndroidCodecMetrics_EnergyUsage(
      'total_energy', (SELECT SUM(joules) FROM mapped_drain_in_watts_with_subsystem),
      'subsystem', (
        SELECT RepeatedField (
          AndroidCodecMetrics_EnergyBreakdown (
            'subsystem', subsystem,
            'energy', CAST((joules) AS DOUBLE)
          )
        ) FROM mapped_drain_in_watts_with_subsystem
     )
  )
);
