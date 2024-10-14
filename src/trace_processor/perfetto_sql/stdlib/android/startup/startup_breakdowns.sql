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

INCLUDE PERFETTO MODULE android.startup.startups;
INCLUDE PERFETTO MODULE intervals.overlap;
INCLUDE PERFETTO MODULE slices.hierarchy;
INCLUDE PERFETTO MODULE slices.with_context;

CREATE OR REPLACE PERFETTO FUNCTION _normalize_android_string(
  name STRING)
RETURNS STRING
AS
SELECT
  CASE
    WHEN $name = 'mm_vmscan_direct_reclaim' THEN 'kernel_memory_reclaim'
    WHEN $name GLOB 'GC: Wait For*' THEN 'userspace_memory_reclaim'
    WHEN ($name GLOB 'monitor contention*' OR $name GLOB 'Lock contention on a monitor lock*')
      THEN 'monitor_contention'
    WHEN $name GLOB 'Lock contention*' THEN 'art_lock_contention'
    WHEN ($name = 'binder transaction' OR $name = 'binder reply') THEN 'binder'
    WHEN $name = 'Contending for pthread mutex' THEN 'mutex_contention'
    WHEN $name GLOB 'dlopen*' THEN 'dlopen'
    WHEN $name GLOB 'VerifyClass*' THEN 'verify_class'
    WHEN $name = 'inflate' THEN 'inflate'
    WHEN $name GLOB 'Choreographer#doFrame*' THEN 'choreographer_do_frame'
    WHEN $name GLOB 'OpenDexFilesFromOat*' THEN 'open_dex_files_from_oat'
    WHEN $name = 'ResourcesManager#getResources' THEN 'resources_manager_get_resources'
    WHEN $name = 'bindApplication' THEN 'bind_application'
    WHEN $name = 'activityStart' THEN 'activity_start'
    WHEN $name = 'activityResume' THEN 'activity_resume'
    WHEN $name = 'activityRestart' THEN 'activity_restart'
    WHEN $name = 'clientTransactionExecuted' THEN 'client_transaction_executed'
    ELSE NULL
    END name;

CREATE OR REPLACE PERFETTO FUNCTION _synthesize_slice_and_thread_state(
  name STRING,
  state STRING,
  io_wait INT,
  irq_context INT)
RETURNS STRING
AS
SELECT
  CASE
    WHEN $name IS NOT NULL THEN $name
    WHEN $io_wait = 1 THEN 'io'
    WHEN $irq_contex = 1 THEN 'irq'
    ELSE $state
    END name;

CREATE OR REPLACE
  PERFETTO
    MACRO
      _filter_thread_states(root_table TableOrSubQuery, key ColumnName)
RETURNS TableOrSubQuery
AS (
  SELECT
    ii.ts,
    ii.dur,
    id_1 AS root_id,
    thread_state.state,
    thread_state.id AS thread_state_id,
    thread_state.io_wait,
    thread_state.irq_context
  FROM
    _interval_intersect
      !(
        (
          (SELECT * FROM thread_state WHERE dur > 0 ORDER BY ts),
          (SELECT * FROM $root_table WHERE dur > 0 ORDER BY ts)),
        ($key))
        ii
  JOIN thread_state
    ON thread_state.id = id_0
);

CREATE OR REPLACE PERFETTO TABLE _startups_unique
AS
SELECT
  row_number() OVER () AS id,
  row_number() OVER () AS startup_id,
  android_startups.dur AS dur,
  android_startups.ts AS ts,
  android_startups.startup_type,
  process.name AS process_name,
  process.upid AS upid,
  thread.utid AS utid
FROM android_startup_processes startup
JOIN android_startups
  USING (startup_id)
JOIN thread
  ON thread.upid = process.upid AND thread.is_main_thread
JOIN process
  ON process.upid = startup.upid
WHERE android_startups.dur > 0
ORDER BY ts;

CREATE OR REPLACE PERFETTO TABLE reparented_slices
AS
SELECT p.id, p.parent_id, p.depth, p.name, thread_slice.ts, thread_slice.dur, thread_slice.utid
FROM
  _slice_remove_nulls_and_reparent
    !((SELECT id, parent_id, depth, _normalize_android_string(name) AS name FROM slice), name)
      p
JOIN thread_slice
  USING (id);

CREATE OR REPLACE PERFETTO TABLE synthesized_slices
AS
SELECT *
FROM _intervals_intersect_root_and_children !(reparented_slices, _startups_unique, utid) s;

CREATE OR REPLACE PERFETTO TABLE synthesized_slices_flat
AS
SELECT f.*, synthesized_slices.name FROM _intervals_flatten !(synthesized_slices) f JOIN synthesized_slices USING (id);

CREATE OR REPLACE PERFETTO TABLE synthesized_thread_states
AS
select * from _filter_thread_states!(_startups_unique, utid);

drop table if exists synthesized_thread_states_slices_sp;
CREATE VIRTUAL TABLE synthesized_thread_states_slices_sp
USING
  SPAN_LEFT_JOIN(
    synthesized_thread_states PARTITIONED root_id, synthesized_slices_flat PARTITIONED root_id);

CREATE OR REPLACE PERFETTO TABLE synthesized_thread_states_slices
AS
SELECT *, _synthesize_slice_and_thread_state(name, state, io_wait, irq_context) AS reason FROM synthesized_thread_states_slices_sp;
