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

DROP VIEW IF EXISTS _postboot_app_process_start;
CREATE PERFETTO VIEW _postboot_app_process_start AS
SELECT process_name, intent, reason, proc_start_dur, bind_app_dur, intent_dur, total_dur
from _android_app_process_starts where proc_start_ts > (select COALESCE(MIN(ts), 0)
FROM thread_slice where name GLOB "*android.intent.action.USER_UNLOCKED*" ORDER BY ts
asc limit 1 );

DROP VIEW IF EXISTS android_post_boot_app_process_starts_metric_output;
CREATE PERFETTO VIEW android_post_boot_app_process_starts_metric_output AS
SELECT AndroidPostBootAppProcessStartsMetric(
  'all_apps', (
    SELECT RepeatedField(
        AndroidPostBootAppProcessStartsMetric_ProcessStart(
            'process_name', process_name,
            'intent', intent,
            'reason', reason,
            'proc_start_dur', proc_start_dur,
            'bind_app_dur', bind_app_dur,
            'intent_dur', intent_dur,
            'total_dur', total_dur
        )
    )
    FROM _postboot_app_process_start
  ),
  'started_by_broadcast', (
    SELECT RepeatedField(
        AndroidPostBootAppProcessStartsMetric_ProcessStart(
            'process_name', process_name,
            'intent', intent,
            'reason', reason,
            'proc_start_dur', proc_start_dur,
            'bind_app_dur', bind_app_dur,
            'intent_dur', intent_dur,
            'total_dur', total_dur
        )
    )
    FROM _postboot_app_process_start where reason = "broadcast"
  ),
  'started_by_service', (
    SELECT RepeatedField(
        AndroidPostBootAppProcessStartsMetric_ProcessStart(
            'process_name', process_name,
            'intent', intent,
            'reason', reason,
            'proc_start_dur', proc_start_dur,
            'bind_app_dur', bind_app_dur,
            'intent_dur', intent_dur,
            'total_dur', total_dur
        )
    )
    FROM _postboot_app_process_start where reason = "service"
  )
);
