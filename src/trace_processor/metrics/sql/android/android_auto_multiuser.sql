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

INCLUDE PERFETTO MODULE android.startup.startups;

-- Collect the last ts for user switch event.
DROP VIEW IF EXISTS auto_mutliuser_user_start;
CREATE PERFETTO VIEW auto_mutliuser_user_start AS
SELECT
  slice.name as event_start_name,
  slice.ts AS user_start_time_ns,
  SUBSTR(name, INSTR(name, '-') + 1, 2) as started_user_id
FROM slice
WHERE (
    slice.name GLOB "UserController.startUser*"
    AND slice.name NOT GLOB "UserController.startUser-10*"
)
ORDER BY ts DESC
LIMIT 1;

-- The metric should represent time elapsed between
-- the latest user start and specific end event
-- like package startup(ex carlauncher) or previous user stop.
DROP TABLE IF EXISTS android_auto_multiuser_timing;
CREATE PERFETTO TABLE android_auto_multiuser_timing AS
SELECT
  started_user_id AS event_start_user_id,
  user_start_time_ns AS event_start_time_ns,
  event_end_time_ns,
  event_end_name,
  event_start_name,
  cast_int!((event_end_time_ns - user_start_time_ns) / 1e6 + 0.5) as duration_ms
FROM (
  SELECT
    ts_end AS event_end_time_ns,
    package as event_end_name
  FROM android_startups
  UNION
  SELECT
    slice.ts as event_end_time_ns,
    slice.name as event_end_name
  FROM slice
  WHERE slice.name GLOB "finishUserStopped-10*"
) as a
JOIN auto_mutliuser_user_start as b
ON a.event_end_time_ns > b.user_start_time_ns;

-- Add user id to process table
DROP VIEW IF EXISTS process_user_id;
CREATE PERFETTO VIEW process_user_id AS
SELECT
  *, (uid - android_appid) / 100000 as user_id
FROM process;

--
-- Previous user(user 10) total CPU time
--
DROP VIEW IF EXISTS user_10_total_cpu_time;
CREATE PERFETTO VIEW user_10_total_cpu_time AS
SELECT
  SUM(dur) / 1e6 as total_cpu_time_ms,
  user_id,
  event_end_name
FROM sched_slice
  JOIN thread USING (utid)
  JOIN process_user_id USING (upid),
  android_auto_multiuser_timing
WHERE
  user_id = 10
  AND ts >= android_auto_multiuser_timing.event_start_time_ns
  AND ts <= android_auto_multiuser_timing.event_end_time_ns
GROUP BY event_end_name;

--
-- Previous user(user 10) total memory usage
--
DROP VIEW IF EXISTS filtered_process;
CREATE PERFETTO VIEW filtered_process AS
SELECT
  c.ts,
  c.value,
  p.name AS proc_name,
  p.user_id,
  event_end_name
FROM counter AS c
  LEFT JOIN process_counter_track AS t
    ON c.track_id = t.id
  LEFT JOIN process_user_id AS p USING (upid),
  android_auto_multiuser_timing
WHERE
  t.name GLOB "mem.rss"
  AND user_id = 10
  AND c.ts >= android_auto_multiuser_timing.event_start_time_ns
  AND c.ts <= android_auto_multiuser_timing.event_end_time_ns;

DROP VIEW IF EXISTS process_rss;
CREATE PERFETTO VIEW process_rss AS
SELECT *,
  ifnull(lag(value) OVER (PARTITION BY proc_name, event_end_name ORDER BY ts), value) AS prev_value
FROM filtered_process;

DROP VIEW IF EXISTS per_process_allocations;
CREATE PERFETTO VIEW per_process_allocations AS
SELECT
  proc_name,
  SUM(value - prev_value) / 1e3 AS alloc_value_kb,
  user_id,
  event_end_name
FROM process_rss
WHERE value - prev_value > 0
GROUP BY proc_name, event_end_name
ORDER BY alloc_value_kb DESC;

DROP VIEW IF EXISTS user_10_total_memory;
CREATE PERFETTO VIEW user_10_total_memory AS
SELECT
  SUM(alloc_value_kb) AS total_memory_usage_kb,
  user_id,
  event_end_name
FROM per_process_allocations
GROUP BY event_end_name;

DROP VIEW IF EXISTS user_switch_combined_data;
CREATE PERFETTO VIEW user_switch_combined_data AS
SELECT
    a.*,
    b.user_id,
    b.total_cpu_time_ms,
    c.total_memory_usage_kb
FROM android_auto_multiuser_timing as a
LEFT JOIN user_10_total_cpu_time as b
    ON a.event_end_name = b.event_end_name
LEFT JOIN user_10_total_memory as c
    ON a.event_end_name = c.event_end_name;

DROP VIEW IF EXISTS android_auto_multiuser_output;
CREATE PERFETTO VIEW android_auto_multiuser_output AS
SELECT AndroidAutoMultiuserMetric(
    'user_switch', (
        SELECT RepeatedField(
            AndroidAutoMultiuserMetric_EventData(
                'user_id', cast_int!(event_start_user_id),
                'start_event', event_start_name,
                'end_event', event_end_name,
                'duration_ms', duration_ms,
                'previous_user_info', AndroidAutoMultiuserMetric_EventData_UserData(
                    'user_id', user_id,
                    'total_cpu_time_ms', total_cpu_time_ms,
                    'total_memory_usage_kb', total_memory_usage_kb
                )
            )
        )
        FROM user_switch_combined_data
    )
);