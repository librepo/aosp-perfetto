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

CREATE PERFETTO VIEW cpu (
  ucpu UINT,
  id UINT,
  type STRING,
  cluster_id UINT,
  processor STRING,
  machine_id UINT
) AS
SELECT
  id AS ucpu,
  cpu AS id,
  'cpu' AS type,
  cluster_id,
  processor,
  machine_id
FROM
  __intrinsic_cpu;

CREATE PERFETTO VIEW cpu_freq (
  id UINT,
  type STRING,
  cpu_id UINT,
  freq UINT,
  machine_id UINT,
  ucpu UINT
) AS
SELECT
  __intrinsic_cpu_freq.id,
  'cpu_freq' AS type,
  cpu.id AS cpu_id,
  freq,
  machine_id,
  cpu.ucpu
FROM
  __intrinsic_cpu_freq LEFT JOIN cpu USING (ucpu);

CREATE PERFETTO VIEW sched_slice (
  id UINT,
  type STRING,
  ts LONG,
  dur LONG,
  cpu UINT,
  utid UINT,
  end_state STRING,
  priority INT,
  machine_id UINT,
  ucpu UINT
) AS
SELECT
  __intrinsic_sched_slice.id,
  'sched_slice' AS type,
  ts,
  dur,
  cpu.id as cpu,
  utid,
  end_state,
  priority,
  machine_id,
  cpu.ucpu
FROM
  __intrinsic_sched_slice LEFT JOIN cpu USING (ucpu) ORDER BY ts;

CREATE PERFETTO VIEW raw (
  id UINT,
  type STRING,
  ts LONG,
  name STRING,
  cpu UINT,
  utid UINT,
  arg_set_id UINT,
  common_flags UINT,
  machine_id UINT,
  ucpu UINT
) AS
SELECT
  __intrinsic_raw.id,
  REPLACE(__intrinsic_raw.type, '__intrinsic_', '') AS type,
  ts,
  name,
  cpu.id as cpu,
  utid,
  arg_set_id,
  common_flags,
  machine_id,
  cpu.ucpu
FROM
  __intrinsic_raw LEFT JOIN cpu using (ucpu) ORDER BY ts;

CREATE PERFETTO VIEW ftrace_event (
  id UINT,
  type STRING,
  ts LONG,
  name STRING,
  cpu UINT,
  utid UINT,
  arg_set_id UINT,
  common_flags UINT,
  machine_id UINT,
  ucpu UINT
) AS
SELECT
  __intrinsic_ftrace_event.id,
  'ftrace_event' AS type,
  ts,
  name,
  cpu.id AS cpu,
  utid,
  arg_set_id,
  common_flags,
  machine_id,
  cpu.ucpu
FROM
  __intrinsic_ftrace_event LEFT JOIN cpu using (ucpu) ORDER BY ts;
