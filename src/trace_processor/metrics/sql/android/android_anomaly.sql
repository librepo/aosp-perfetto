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

CREATE OR REPLACE PERFETTO TABLE android_binder_serial_count_per_second
AS
WITH unagg AS (
  SELECT
    'outgoing' AS type,
    client_process AS process_name,
    client_pid AS pid,
    client_ts AS ts,
    COUNT()
      OVER (
        PARTITION BY client_upid
        ORDER BY client_ts
        RANGE BETWEEN CAST(1e9 AS INT64) PRECEDING AND CURRENT ROW
      ) AS count_per_second
    FROM android_binder_txns
   UNION ALL
  SELECT
    'incoming' AS type,
    server_process AS process_name,
    server_pid AS pid,
    server_ts AS ts,
    COUNT()
      OVER (
        PARTITION BY server_upid
        ORDER BY server_ts
        RANGE BETWEEN CAST(1e9 AS INT64) PRECEDING AND CURRENT ROW
      ) AS count_per_second
    FROM android_binder_txns
) SELECT type, process_name, pid, MAX(count_per_second) AS max_count_per_second
  FROM unagg
  GROUP BY type, pid;

CREATE OR REPLACE PERFETTO VIEW android_anomaly_output AS
SELECT AndroidAnomalyMetric(
  'binder_serial_process_breakdown', (
    SELECT RepeatedField(
      AndroidAnomalyMetric_BinderSerial(
        'type', type,
        'process_name', process_name,
        'pid', pid,
        'max_count_per_second', max_count_per_second
      )
    )
    FROM android_binder_serial_count_per_second
  )
);
