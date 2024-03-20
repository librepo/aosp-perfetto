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
INCLUDE PERFETTO MODULE android.oom_adjuster;

DROP VIEW IF EXISTS android_oom_adjuster_unagg_output;
CREATE PERFETTO VIEW android_oom_adjuster_unagg_output AS
SELECT AndroidOomAdjusterUnaggMetric(
  'oom_adjuster_events', (
    SELECT RepeatedField(
      AndroidOomAdjusterUnaggMetric_OomAdjusterEvent(
        'ts', ts,
        'dur', dur,
        'score', score,
        'bucket', bucket,
        'process_name', process_name,
        'oom_adj_id', oom_adj_id,
        'oom_adj_ts', oom_adj_ts,
        'oom_adj_dur', oom_adj_dur,
        'oom_adj_track_id', oom_adj_track_id,
        'oom_adj_thread_name', oom_adj_thread_name,
        'oom_adj_reason', oom_adj_reason,
        'oom_adj_trigger', oom_adj_trigger
      )
    ) FROM  android_oom_adj_intervals
  )
);
