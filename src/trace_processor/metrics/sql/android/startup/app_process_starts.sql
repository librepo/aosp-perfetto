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

INCLUDE PERFETTO MODULE android.app_process_starts;

DROP VIEW IF EXISTS _app_process_start;
CREATE VIEW _app_process_start AS
SELECT process_name, intent, reason, proc_start_dur, intent_dur, total_dur
FROM _android_app_process_starts;

-- DROP VIEW IF EXISTS _app_process_start_broadcasts;
-- CREATE VIEW _app_process_start_broadcasts AS
-- SELECT process_name, intent, reason, proc_start_dur, intent_dur, total_dur
-- FROM _android_app_process_starts WHERE reason = "broadcast";

DROP VIEW IF EXISTS postboot_app_process_start;
CREATE VIEW postboot_app_process_start AS
SELECT process_name, intent, reason, proc_start_dur, intent_dur, total_dur
from _android_app_process_starts where intent_ts > (select COALESCE(MIN(ts), 0)
FROM thread_slice where name like "%boot_completed%" ORDER BY ts asc limit 1 );

-- DROP VIEW IF EXISTS postboot_app_process_start_broadcasts;
-- CREATE VIEW postboot_app_process_start_broadcasts AS
-- SELECT process_name, intent, reason, proc_start_dur, intent_dur, total_dur
-- from _android_app_process_starts WHERE reason = "broadcast" AND
-- intent_ts > (select COALESCE(MIN(ts), 0) FROM thread_slice WHERE
--             name like "%boot_completed%" ORDER BY ts asc limit 1);

DROP VIEW IF EXISTS postboot_app_process_start_output;
CREATE PERFETTO VIEW postboot_app_process_start_output AS
SELECT AndroidPostBootAppProcessStartsMetric(
  'all_apps', (
    SELECT RepeatedField(
        AndroidPostBootAppProcessStartsMetric_ProcessStart(
            'process_name', process_name,
            'intent', intent,
            'reason', reason,
            'proc_start_dur', proc_start_dur,
            'intent_dur', intent_dur,
            'total_dur', total_dur
        )
    )
    FROM postboot_app_process_start
  ),
  'started_by_broadcast', (
    SELECT RepeatedField(
        AndroidPostBootAppProcessStartsMetric_ProcessStart(
            'process_name', process_name,
            'intent', intent,
            'reason', reason,
            'proc_start_dur', proc_start_dur,
            'intent_dur', intent_dur,
            'total_dur', total_dur
        )
    )
    FROM postboot_app_process_start where reason = "broadcast"
  )
);

DROP VIEW IF EXISTS app_process_start_output;
CREATE PERFETTO VIEW app_process_start_output AS
SELECT AndroidAppProcessStartsMetric(
  'all_apps', (
    SELECT RepeatedField(
        AndroidAppProcessStartsMetric_ProcessStart(
            'process_name', process_name,
            'intent', intent,
            'reason', reason,
            'proc_start_dur', proc_start_dur,
            'intent_dur', intent_dur,
            'total_dur', total_dur
        )
    )
    FROM _app_process_start
  ),
  'started_by_broadcast', (
    SELECT RepeatedField(
        AndroidAppProcessStartsMetric_ProcessStart(
            'process_name', process_name,
            'intent', intent,
            'reason', reason,
            'proc_start_dur', proc_start_dur,
            'intent_dur', intent_dur,
            'total_dur', total_dur
        )
    )
    FROM postboot_app_process_start_broadcasts where reason = "broadcast"
  )
);
