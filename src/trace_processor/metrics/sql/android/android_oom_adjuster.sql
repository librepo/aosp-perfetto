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

DROP VIEW IF EXISTS android_oom_adjuster_output;
CREATE PERFETTO VIEW android_oom_adjuster_output AS
SELECT AndroidOomAdjusterMetric(
  'oom_adjuster_transition_counts_by_process', (
    SELECT RepeatedField(
      AndroidOomAdjusterMetric_OomAdjusterTransitionCounts(
        'name', process_name,
        'previous_bucket', prev_bucket,
        'bucket', bucket,
        'count', count
      )
    ) FROM  (
        WITH cte AS (SELECT LAG(bucket) OVER (PARTITION BY upid ORDER BY ts) AS prev_bucket, ts, bucket, process_name FROM android_oom_adj_intervals)
        SELECT prev_bucket, bucket, count(ts) as count, process_name FROM cte GROUP BY process_name, bucket, prev_bucket
      )
  ),
  'oom_adjuster_transition_counts_global', (
    SELECT RepeatedField(
      AndroidOomAdjusterMetric_OomAdjusterTransitionCounts(
        'name', name,
        'previous_bucket', prev_bucket,
        'bucket', bucket,
        'count', count
      )
    )
    FROM (
      WITH cte AS (SELECT LAG(bucket) OVER (PARTITION BY upid ORDER BY ts) AS prev_bucket, ts, bucket FROM android_oom_adj_intervals)
      SELECT prev_bucket, bucket, count(ts) as count, "GLOBAL" as name FROM cte GROUP BY bucket, prev_bucket
    )
  ),
  'oom_adjuster_transition_counts_by_oom_adj_reason',(
    SELECT RepeatedField(
      AndroidOomAdjusterMetric_OomAdjusterTransitionCounts(
        'name', name,
        'previous_bucket', prev_bucket,
        'bucket', bucket,
        'count', count
      )
    )
    FROM (
      WITH cte AS (SELECT LAG(bucket) OVER (PARTITION BY upid ORDER BY ts) AS prev_bucket, ts, bucket, oom_adj_reason FROM android_oom_adj_intervals)
      SELECT prev_bucket, bucket, count(ts) as count, oom_adj_reason as name FROM cte GROUP BY bucket, prev_bucket, oom_adj_reason
    )
  ),
  'oom_adjuster_duration_agg_global',(SELECT RepeatedField(
    AndroidOomAdjusterMetric_OomAdjusterDurationAggregation(
          'name', name,
          'avg_dur', avg_dur,
          'min_dur',  min_dur,
          'max_dur', max_dur,
          'total_dur', total_dur
    )) FROM (SELECT 'GLOBAL' as name, AVG(oom_adj_dur) as avg_dur, MIN(oom_adj_dur) as min_dur, MAX(oom_adj_dur) as max_dur, SUM(oom_adj_dur) as total_dur
          FROM android_oom_adj_intervals)
  ),
  'oom_adjuster_duration_agg_by_process',(SELECT RepeatedField(
      AndroidOomAdjusterMetric_OomAdjusterDurationAggregation(
          'name', name,
          'avg_dur', avg_dur,
          'min_dur',  min_dur,
          'max_dur', max_dur,
          'total_dur', total_dur
      )
  ) FROM (SELECT process_name as name, AVG(oom_adj_dur) as avg_dur, MIN(oom_adj_dur) as min_dur, MAX(oom_adj_dur) as max_dur, SUM(oom_adj_dur) as total_dur
          FROM android_oom_adj_intervals GROUP BY process_name)
  ),
  'oom_adjuster_duration_agg_by_oom_adj_reason',(SELECT RepeatedField(
      AndroidOomAdjusterMetric_OomAdjusterDurationAggregation(
          'name', name,
          'avg_dur', avg_dur,
          'min_dur',  min_dur,
          'max_dur', max_dur,
          'total_dur', total_dur
      )
  ) FROM (SELECT oom_adj_reason as name, AVG(oom_adj_dur) as avg_dur, MIN(oom_adj_dur) as min_dur, MAX(oom_adj_dur) as max_dur, SUM(oom_adj_dur) as total_dur
      FROM android_oom_adj_intervals GROUP BY oom_adj_reason)
  )
);
