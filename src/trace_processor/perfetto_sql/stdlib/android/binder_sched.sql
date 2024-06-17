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
--

INCLUDE PERFETTO MODULE android.binder;
INCLUDE PERFETTO MODULE linux.cpu.frequency;
INCLUDE PERFETTO MODULE intervals.overlap;

CREATE OR REPLACE PERFETTO TABLE _binder_graph
AS
WITH
  parent AS (
    SELECT binder_txn.id, binder_reply.binder_txn_id AS parent_id
    FROM slice binder_txn
    LEFT JOIN ancestor_slice(binder_txn.id) anc
      ON anc.name = 'binder reply'
    LEFT JOIN android_binder_txns binder_reply
      ON binder_reply.binder_reply_id = anc.id
    WHERE binder_txn.name = 'binder transaction'
    GROUP BY binder_txn.id
    HAVING anc.depth IS NULL OR anc.depth = MIN(anc.depth)
  ),
  graph AS (
    SELECT
      binder_txn_id AS root_id,
      slice_out AS child_id
    FROM android_binder_txns
    JOIN following_flow(binder_txn_id)
  )
SELECT
  root_id,
  server_ts AS server_root_ts,
  server_dur AS server_root_dur,
  client_ts AS client_root_ts,
  client_dur AS client_root_dur,
  id,
  parent_id,
  client_ts,
  client_dur,
  client_utid,
  server_ts,
  server_dur,
  server_utid
FROM graph
JOIN parent
  ON parent.id = graph.child_id
JOIN android_binder_txns
  ON id = binder_txn_id;

CREATE OR REPLACE PERFETTO TABLE _binder_client_flat
AS
WITH
  graph AS (
    SELECT
      root_id,
      client_root_ts AS root_ts,
      client_root_dur AS root_dur,
      id,
      parent_id,
      client_ts AS ts,
      client_dur AS dur,
      client_utid AS utid
    FROM _binder_graph
  ),
  rooted AS (
    SELECT DISTINCT root_id FROM graph
    EXCEPT
    SELECT DISTINCT id AS root_id FROM graph WHERE parent_id IS NOT NULL
  ), rooted_graph AS (
    SELECT * FROM graph JOIN rooted USING (root_id)
  )
  SELECT
  graph.root_id,
  graph.ts AS client_root_ts,
  graph.dur AS client_root_dur,
  flat.id AS binder_client_id,
  flat.ts,
  flat.dur,
  graph.utid
FROM rooted_graph graph
JOIN _intervals_flatten!(rooted_graph) flat
  USING (id)
WHERE flat.dur > 0;

CREATE OR REPLACE PERFETTO TABLE _binder_server_flat
AS
WITH
  graph AS (
    SELECT
      root_id,
      server_root_ts AS root_ts,
      server_root_dur AS root_dur,
      id,
      parent_id,
      server_ts AS ts,
      server_dur AS dur,
      server_utid AS utid
    FROM _binder_graph
  ),
  rooted AS (
    SELECT DISTINCT root_id FROM graph
    EXCEPT
    SELECT DISTINCT id AS root_id FROM graph WHERE parent_id IS NOT NULL
  ), rooted_graph AS (
    SELECT * FROM graph JOIN rooted USING (root_id)
  ) SELECT
  graph.root_id,
  graph.ts AS server_root_ts,
  graph.dur AS server_root_dur,
  flat.id AS binder_server_id,
  flat.ts,
  flat.dur,
  graph.utid
FROM rooted_graph graph
JOIN _intervals_flatten!(rooted_graph) flat
  USING (id)
WHERE flat.dur > 0;

DROP TABLE IF EXISTS _binder_client_flat_sched_sp;
CREATE VIRTUAL TABLE _binder_client_flat_sched_sp
USING
  SPAN_JOIN(_binder_client_flat PARTITIONED utid, sched PARTITIONED utid);

DROP TABLE IF EXISTS _binder_server_flat_sched_sp;
CREATE VIRTUAL TABLE _binder_server_flat_sched_sp
USING
  SPAN_JOIN(_binder_server_flat PARTITIONED utid, sched PARTITIONED utid);

CREATE OR REPLACE PERFETTO VIEW _binder_client_flat_view
AS
SELECT
  root_id,
  client_root_ts,
  client_root_dur,
  binder_client_id,
  ts,
  dur,
  utid AS client_utid,
  cpu AS client_cpu
FROM _binder_client_flat_sched_sp;

CREATE OR REPLACE PERFETTO VIEW _binder_server_flat_view
AS
SELECT
  root_id,
  server_root_ts,
  server_root_dur,
  binder_server_id,
  ts,
  dur,
  utid AS server_utid,
  cpu AS server_cpu
FROM _binder_server_flat_sched_sp;

DROP TABLE IF EXISTS _binder_client_server_sched_sp;
CREATE VIRTUAL TABLE _binder_client_server_sched_sp
USING
  SPAN_LEFT_JOIN(
    _binder_client_flat_view PARTITIONED root_id, _binder_server_flat_view PARTITIONED root_id);

DROP TABLE IF EXISTS _binder_server_client_sched_sp;
CREATE VIRTUAL TABLE _binder_server_client_sched_sp
USING
  SPAN_LEFT_JOIN(
    _binder_server_flat_view PARTITIONED root_id, _binder_client_flat_view PARTITIONED root_id);

CREATE OR REPLACE PERFETTO TABLE _binder_sched
AS
WITH
  x AS (
    SELECT
      root_id,
      client_root_ts AS root_ts,
      client_root_dur AS root_dur,
      binder_client_id AS id,
      ts,
      dur,
      client_utid AS utid,
      client_cpu AS cpu
    FROM _binder_client_server_sched_sp
    UNION ALL
    SELECT
      root_id,
      server_root_ts AS root_ts,
      server_root_dur AS root_dur,
      binder_server_id AS id,
      ts,
      dur,
      server_utid AS utid,
      server_cpu AS cpu
    FROM _binder_server_client_sched_sp
  )
SELECT
  id AS child_binder_txn_id,
  android_binder_txns.aidl_name AS child_aidl_name,
  ts,
  dur,
  utid,
  cpu,
  root_txns.*
FROM x
JOIN android_binder_txns
  ON android_binder_txns.binder_txn_id = id
JOIN android_binder_txns root_txns
  ON root_txns.binder_txn_id = root_id
GROUP BY root_id, ts;

DROP TABLE IF EXISTS _binder_sched_freq_sp;
CREATE VIRTUAL TABLE _binder_sched_freq_sp
USING
  SPAN_LEFT_JOIN(_binder_sched PARTITIONED cpu, cpu_frequency_counters PARTITIONED cpu);

CREATE OR REPLACE PERFETTO TABLE binder_sched AS
SELECT *, dur * (IIF(freq = -1, 0, freq) / 1e12) AS mcycles FROM _binder_sched_freq_sp;
