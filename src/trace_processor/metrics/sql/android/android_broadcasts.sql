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
INCLUDE PERFETTO MODULE android.broadcasts;

DROP VIEW IF EXISTS android_broadcasts_output;
CREATE PERFETTO VIEW android_broadcasts_output AS
SELECT AndroidBroadcastsMetric(
  'process_count_by_intent', (
    SELECT RepeatedField(
      AndroidBroadcastsMetric_BroadcastCountAggregation(
        'name', intent_action,
        'count', process_name_counts
      )
    )
    FROM (
      SELECT
        intent_action,
        COUNT(process_name) as process_name_counts
      FROM _android_broadcasts_minsdk_u
      GROUP BY intent_action
    )
  ),
  'process_count_by_queue_id', (
    SELECT RepeatedField(
      AndroidBroadcastsMetric_BroadcastCountAggregation(
        'name', queue_id_str,
        'count', process_name_counts
      )
    )
    FROM (
      SELECT
        CAST(queue_id as text) AS queue_id_str,
        COUNT(process_name) as process_name_counts
      FROM _android_broadcasts_minsdk_u
      GROUP BY queue_id
    )
  ),
  'avg_brodcast_duration_by_intent', (
    SELECT RepeatedField(
      AndroidBroadcastsMetric_BroadcastDurationAggregation(
        'name', intent_action,
        'duration', average_duration
      )
    )
    FROM (
      SELECT
        intent_action,
        AVG(dur) as average_duration
      FROM _android_broadcasts_minsdk_u
      GROUP BY intent_action
    )
  ),  'avg_brodcast_duration_by_queue_id', (
    SELECT RepeatedField(
      AndroidBroadcastsMetric_BroadcastDurationAggregation(
        'name', queue_id_str,
        'duration', average_duration
      )
    )
    FROM (
      SELECT
        CAST(queue_id as text) as queue_id_str,
        AVG(dur) as average_duration
      FROM _android_broadcasts_minsdk_u
      GROUP BY queue_id
    )
  )
)