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

INCLUDE PERFETTO MODULE android.binder_breakdown;
INCLUDE PERFETTO MODULE linux.cpu.utilization.thread;
INCLUDE PERFETTO MODULE linux.cpu.utilization.slice;
INCLUDE PERFETTO MODULE slices.with_context;
INCLUDE PERFETTO MODULE slices.cpu_time;
INCLUDE PERFETTO MODULE slices.flat_slices;


SELECT RUN_METRIC('android/android_cpu.sql');
SELECT RUN_METRIC('android/android_powrails.sql');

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
DROP TABLE IF EXISTS android_codec_process;
CREATE PERFETTO TABLE android_codec_process AS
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

CREATE OR REPLACE PERFETTO FUNCTION extract_codec_string_after(slice_name STRING, limiter STRING)
RETURNS STRING AS
SELECT CASE
  -- Delimit with the first occurrence
  WHEN instr($slice_name, $limiter) > 0
  THEN substr($slice_name, instr($slice_name, $limiter) + length($limiter), length($slice_name))
  ELSE $slice_name
END;

-- Traits strings from codec framework
DROP TABLE IF EXISTS trace_trait_table;
CREATE TABLE trace_trait_table(trace_trait TEXT UNIQUE);
INSERT INTO trace_trait_table VALUES
  ('MediaCodec::%'),
  ('CCodec::%'),
  ('CCodecBufferChannel::%'),
  ('C2PooledBlockPool::%'),
  ('C2hal::%'),
  ('ACodec::%'),
  ('FrameDecoder::%'),
  ('%android.hardware.media.c2.%'),
  ('MediaCodec::msg%');

-- Maps traits to slice strings. Any string with '@' is considered to indicate
-- the same trace with different information.Hence those strings are delimited
-- using '@' and considered as part of single slice.

-- View to hold slice ids(sid) and the assigned slice ids for codec slices.
DROP TABLE IF EXISTS codec_slices;
CREATE PERFETTO TABLE codec_slices AS
WITH
  __codec_slices AS (
    SELECT DISTINCT
      CASE WHEN instr(name, 'hardware.media.c2.') > 0
      THEN extract_codec_string_after(name, 'hardware.media.c2.')
      ELSE extract_codec_string(name, '(') END AS codec_string,
      slice.id AS sid,
      slice.name AS sname
    FROM slice
    JOIN trace_trait_table ON slice.name like trace_trait
  ),
  _codec_slices AS (
    SELECT DISTINCT codec_string,
      ROW_NUMBER() OVER() AS codec_slice_idx
    FROM __codec_slices
    GROUP BY codec_string
  )
SELECT
  codec_slice_idx,
  a.codec_string,
  sid
FROM __codec_slices a
JOIN _codec_slices b USING(codec_string);

-- Combine slice and and cpu dur and cycles info
DROP TABLE IF EXISTS codec_slice_cpu_running;
CREATE PERFETTO TABLE codec_slice_cpu_running AS
SELECT
  codec_string,
  MIN(ts) AS ts,
  MAX(ts + t.dur) AS max_ts,
  SUM(t.dur) AS dur,
  SUM(ct.cpu_time) AS cpu_run_ns,
  AVG(t.dur) AS avg_dur_ns,
  CAST(SUM(millicycles) AS INT64) AS cpu_cycles,
  CAST(SUM(millicycles) / 1e9 AS INT64) AS cpu_mega_cycles,
  CASE WHEN INSTR(cc.thread_name, 'binder') > 0 THEN 'binder' ELSE cc.thread_name END as thread_name_n,
  cc.process_name,
  COUNT (*) as count
FROM codec_slices
JOIN thread_slice t ON(sid = t.id)
JOIN thread_slice_cpu_cycles cc ON(sid = cc.id)
JOIN thread_slice_cpu_time ct ON(sid = ct.id)
GROUP BY codec_slice_idx, thread_name_n, cc.process_name;

-- Codec framework message latencies
DROP TABLE IF EXISTS  fwk_looper_msg_latency;
CREATE PERFETTO TABLE fwk_looper_msg_latency AS
SELECT
  name,
  COUNT(*) AS count,
  MAX(dur/1e3) as max_us,
  MIN(dur/1e3) as min_us,
  AVG(dur)/1e3 as avg_us,
  SUM(dur)/1e3 as agg_us
FROM slice WHERE name LIKE 'MediaCodec::msg%'
GROUP BY name;


-- POWER consumed during codec use.
DROP VIEW IF EXISTS codec_power_mw;
CREATE PERFETTO VIEW codec_power_mw AS
SELECT
  AndroidCodecMetrics_Rail_Info (
    'energy', tot_used_power,
    'power_mw', tot_used_power / (powrail_end_ts - powrail_start_ts)
  ) AS proto,
  name
FROM avg_used_powers;

-- Quantifying binders
DROP TABLE IF EXISTS codec_binder_breakdown;
CREATE PERFETTO TABLE codec_binder_breakdown AS
SELECT
  aidl_name,
  SUM(aidl_dur) AS total_aidl_dur,
  client_process,
  client_thread,
  SUM(client_dur) AS total_client_dur,
  server_process,
  server_thread,
  SUM(server_dur) AS total_server_dur,
  AVG(aidl_dur) AS avg_aidl_dur,
  AVG(client_dur + server_dur) as avg_txn_dur,
  COUNT(*) AS num_txns
  FROM android_binder_txns
  WHERE aidl_name LIKE '%ndk::android.hardware.media.c2%'
  GROUP BY aidl_name, client_process, client_thread
  ORDER BY num_txns DESC;

-- Quatifying android codec slice delta
-- this will account for all 
DROP TABLE IF EXISTS input_buffer_latency;
CREATE PERFETTO TABLE input_buffer_latency AS
WITH 
  interesting_slices_for_queueinput_with_binder AS 
  (SELECT 
    id,
    ts,
    dur,
    track_id,
    extract_codec_string(name, '@') AS name
  FROM slices
  WHERE name LIKE '%android.hardware.media.c2.IComponent::%::client' OR
        name LIKE 'MediaCodec::%#native' OR
        name like 'sendOutputBuffers'),
  ancestors_ AS(
  SELECT
  interesting_slices_for_queueinput_with_binder.id as root_id,
  interesting_slices_for_queueinput_with_binder.id as myid,
   extract_codec_string(ancestor__.name, '@') as ancestor_name,
   ancestor__.dur as ancestor_dur,
   ancestor__.ts as ancestor_ts
  FROM interesting_slices_for_queueinput_with_binder
  LEFT JOIN ancestor_slice(interesting_slices_for_queueinput_with_binder.id) as ancestor__),
  iiinlatency AS(
  SELECT 
    interesting_slices_for_queueinput_with_binder.id as root_id,
    -- not used
    interesting_slices_for_queueinput_with_binder.id as myid,
    -- name as is
    interesting_slices_for_queueinput_with_binder.name as name,
    extract_codec_string(name, '#') as name_base,
    extract_codec_string_after(name, '#') as d_name,
    interesting_slices_for_queueinput_with_binder.dur as dur,
    interesting_slices_for_queueinput_with_binder.ts as ts
    FROM interesting_slices_for_queueinput_with_binder
  UNION ALL
  SELECT
    root_id,
    -- not used
    myid,
    ancestor_name,
    -- extracting name removing @ and until #; but assume @ comes after #
    extract_codec_string(ancestor_name, '#') AS name_base,
    -- extracting name removing @ and from # to end
    extract_codec_string_after(ancestor_name, '#') AS d_name,
    ancestor_dur as dur,
    ancestor_ts as ts
  FROM ancestors_),
  iinlatency AS(
  SELECT 
    *,
    dur - LEAD(dur,1,dur) over(PARTITION by root_id order by ts) as latency_ns,
    concat_ws('-', d_name, LEAD(d_name) over(PARTITION by root_id ORDER BY ts)) as latency_desc
  FROM iiinlatency)
SELECT
  name_base as name,
  COUNT(*) as count,
  cast_double!(MAX(latency_ns)/1e3) as max_us,
  cast_double!(MIN(latency_ns)/1e3) as min_us,
  cast_double!(AVG(latency_ns)/1e3) as avg_us,
  SUM(latency_ns)/1e3 as agg_us
  FROM iinlatency
  WHERE latency_ns > 0
  GROUP BY latency_desc, name_base
  UNION ALL
  SELECT * FROM fwk_looper_msg_latency;

-- Qualifying individual slice latency
  DROP TABLE IF EXISTS latency_codec_slices;
  CREATE PERFETTO TABLE latency_codec_slices AS
  WITH
    _root_slices AS (
      SELECT * FROM slice WHERE parent_id IS NULL
    ),
    _child_slices AS (
      SELECT anc.id AS root_id, slice.*
      FROM slice
      JOIN ancestor_slice(slice.id) anc
      WHERE slice.parent_id IS NOT NULL
    ),
    _flat_slices AS(
      SELECT id, ts, dur, root_id
      FROM _intervals_flatten !(_intervals_merge_root_and_children!(_root_slices, _child_slices))
    ),
    __slice_flattened AS (
      SELECT
        id AS slice_id,
        root_id,
        _flat_slices.ts,
        _flat_slices.dur,
        depth,
        name,
        track_id,
        utid,
        tid,
        thread_name,
        upid,
        pid,
        process_name
      FROM _flat_slices
      JOIN thread_slice
        USING (id)
    ), 
    _filtered_raw_codec_flattened_slices AS(
      SELECT 
      extract_codec_string(name, '@') as normalized_name,
      * FROM __slice_flattened
      JOIN trace_trait_table ON name like trace_trait
    ),
    _filtered_agg_codec_flattened_slices AS(
      SELECT
        root_id,
        normalized_name,
        SUM(dur)/1e3 AS _agg_us
      FROM _filtered_raw_codec_flattened_slices
      GROUP BY slice_id, root_id
      ORDER BY depth)
  SELECT
    normalized_name,
    COUNT(*) as count,
    cast_double!(MAX(_agg_us)) as max_us,
    cast_double!(MIN(_agg_us)) as min_us,
    cast_double!(AVG(_agg_us)) as avg_us,
    SUM(_agg_us) as agg_us
    FROM _filtered_agg_codec_flattened_slices
    GROUP BY normalized_name
    UNION ALL
    SELECT * FROM fwk_looper_msg_latency;

-- Generate proto for the trace
DROP VIEW IF EXISTS metrics_per_slice_type;
CREATE PERFETTO VIEW metrics_per_slice_type AS
SELECT
  process_name,
  thread_name_n,
  codec_string,
  AndroidCodecMetrics_Detail(
    'total_cpu_ns', CAST(dur AS INT64),
    'running_cpu_ns', CAST(cpu_run_ns AS INT64),
    'cpu_cycles', CAST(cpu_cycles AS INT64),
    'cpu_mega_cycles', CAST(cpu_mega_cycles AS INT64),
    'avg_time_ns', CAST(avg_dur_ns AS INT64),
    'count', count
  ) AS proto
FROM codec_slice_cpu_running;

-- Generating codec framework cpu metric
DROP VIEW IF EXISTS codec_metrics_output;
CREATE PERFETTO VIEW codec_metrics_output AS
SELECT AndroidCodecMetrics (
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
        'codec_str', codec_string,
        'process', AndroidCodecMetrics_CodecFunction_Process(
          'name', process_name,
          'thread', AndroidCodecMetrics_CodecFunction_Process_Thread(
            'name', thread_name_n,
            'detail', metrics_per_slice_type.proto
          )
        )
        -- 's_codec_info', concat_ws('-', codec_string, process_name, thread_name_n),
        -- 'detail', metrics_per_slice_type.proto
      )
    ) FROM metrics_per_slice_type
  ),
  'latency', (
    SELECT RepeatedField ( 
      AndroidCodecMetrics_LatencyDetails(
        'name', normalized_name,
        'info', AndroidCodecMetrics_LatencyDetails_Info(
                 'metric', AndroidCodecMetrics_LatencyDetails_Info_Details(
                    'max_us', max_us,
                    'min_us', min_us,
                    'avg_us', avg_us,
                    'agg_us', agg_us,
                    'count', count
                  )
                )
      )
    ) FROM latency_codec_slices
  ),
  'energy', (
    AndroidCodecMetrics_Energy(
      'total_energy', (SELECT SUM(tot_used_power) FROM avg_used_powers),
      'duration', (SELECT MAX(powrail_end_ts) - MIN(powrail_start_ts)  FROM avg_used_powers),
      'power_mw', (SELECT SUM(tot_used_power) /  (MAX(powrail_end_ts) - MIN(powrail_start_ts)) FROM avg_used_powers),
      'rail', (
        SELECT RepeatedField (
          AndroidCodecMetrics_Rail (
            'name', name,
            'info', codec_power_mw.proto
          )
        ) FROM codec_power_mw
      )
    )
  )
);
