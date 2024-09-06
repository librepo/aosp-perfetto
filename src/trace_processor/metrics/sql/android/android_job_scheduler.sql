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

INCLUDE PERFETTO MODULE counters.intervals;

SELECT RUN_METRIC('android/android_batt.sql');

DROP TABLE IF EXISTS ChargingStates;
CREATE PERFETTO TABLE ChargingStates AS
  SELECT *
  FROM (
    WITH
      _counter AS (
        SELECT counter.id, ts, 0 AS track_id, value
        FROM counter
        JOIN counter_track
          ON counter_track.id = counter.track_id
        WHERE name = 'BatteryStatus'
      )
    SELECT
      ts,
      dur,
      CASE
        value
        -- 0 and 1 are both unknown
        WHEN 2 THEN 'Charging'
        WHEN 3 THEN 'Discharging'
        -- special case when charger is present but battery isn't charging
        WHEN 4 THEN 'Not charging'
        WHEN 5 THEN 'Full'
        ELSE 'unknown'
        END AS charging_state
    FROM counter_leading_intervals !(_counter)
    UNION
    SELECT TRACE_START(), TRACE_END() - TRACE_START(), 'unknown'
    WHERE NOT EXISTS (
      SELECT * FROM _counter
    )
  );

DROP TABLE IF EXISTS ScreenStates;
CREATE PERFETTO TABLE ScreenStates AS
  SELECT * FROM (
    SELECT
      ts,
      dur,
      CASE value
        WHEN 1 THEN 'Screen off'
        WHEN 2 THEN 'Screen on'
        WHEN 3 THEN 'Always-on display (doze)'
        ELSE 'unknown'
        END AS screen_state
    FROM screen_state_span
    UNION
    SELECT TRACE_START(), TRACE_END() - TRACE_START(), 'unknown'
    WHERE NOT EXISTS (
      SELECT * FROM screen_state_span
    )
  );

DROP TABLE IF EXISTS ChargingScreenStates;
CREATE PERFETTO TABLE ChargingScreenStates USING
SPAN_JOIN(ChargingStates, ScreenStates);

DROP TABLE IF EXISTS JobStates;
CREATE PERFETTO TABLE JobStates
AS
SELECT
  s.ts,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.job_name') AS job_name,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.state') AS state,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.internal_stop_reason')
    AS internal_stop_reason,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.public_stop_reason') AS public_stop_reason,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.effective_priority') AS effective_priority,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_battery_not_low_constraint')
    == 1 AS has_battery_not_low_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_charging_constraint')
    == 1 AS has_charging_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_connectivity_constraint')
    == 1 AS has_connectivity_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_content_trigger_constraint')
    == 1 AS has_content_trigger_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_deadline_constraint')
    == 1 AS has_deadline_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_idle_constraint')
    == 1 AS has_idle_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_storage_not_low_constraint')
    == 1 AS has_storage_not_low_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_timing_delay_constraint')
    == 1 AS has_timing_delay_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_prefetch') == 1 AS is_prefetch,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_requested_expedited_job')
    == 1 AS is_requested_expedited_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_running_as_expedited_job')
    == 1 AS is_running_as_expedited_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.job_id') AS job_id,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.num_previous_attempts')
    AS num_previous_attempts,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.requested_priority') AS requested_priority,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.standby_bucket') AS standby_bucket,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_periodic') == 1 AS is_periodic,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_periodic') == 1 AS has_flex_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_requested_as_user_initiated_job')
    == 1 AS is_requested_as_user_initiated_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_running_as_user_initiated_job')
    == 1 AS is_running_as_user_initiated_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.deadline_ms') AS deadline_ms,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.job_start_latency_ms')
    AS job_start_latency_ms,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.num_uncompleted_work_items')
    AS num_uncompleted_work_items,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.proc_state') AS proc_state
FROM
  track t
JOIN slice s
  ON (s.track_id = t.id)
WHERE
  t.name = 'Statsd Atoms' AND s.name = 'scheduled_job_state_changed';

DROP TABLE IF EXISTS JobStarted;
CREATE PERFETTO TABLE JobStarted AS
WITH cte AS (
  SELECT
    *,
    LEAD(ts, 1, TRACE_END()) OVER (PARTITION BY job_id ORDER BY ts) - ts AS dur,
    --- Filter out statsd lossy issue.
    LEAD(ts, 1) OVER (PARTITION BY job_id ORDER BY ts) IS NULL AS is_end_slice
  FROM JobStates
)
SELECT
  CASE
    WHEN substr(job_name, 1, 1) = '@' THEN
      CASE
        WHEN substr(STR_SPLIT(job_name, '/', 1), 1, 3) = 'com' THEN STR_SPLIT(job_name, '/', 1)
        ELSE STR_SPLIT(STR_SPLIT(job_name, '/', 0), '@', 2)
      END
    ELSE STR_SPLIT(job_name, '/', 0)
    END AS package_name,
  CASE
    WHEN substr(job_name, 1, 1) = '@' THEN STR_SPLIT(job_name, '@', 1)
    ELSE STR_SPLIT(job_name, '/', 1)
    END AS job_namespace,
  *
FROM cte WHERE
  state NOT IN ('FINISHED', 'CANCELLED', 'SCHEDULED')
  AND is_end_slice = FALSE;

DROP TABLE IF EXISTS JobConstraints;
CREATE PERFETTO TABLE JobConstraints AS
SELECT JobStarted.*,
  HASH(JobStarted.package_name || JobStarted.job_id) as hash
FROM JobStarted LEFT JOIN JobStates USING (ts, job_id);

DROP TABLE IF EXISTS JobConstraintsChargingScreenStates;
CREATE PERFETTO TABLE JobConstraintsChargingScreenStates
USING
  SPAN_JOIN(ChargingScreenStates, JobConstraints PARTITIONED hash);

DROP TABLE IF EXISTS job_scheduler_metric_output;
CREATE PERFETTO TABLE job_scheduler_metric_output AS
SELECT AndroidJobSchedulerMetric(
  'job_scheduler_state', (
    SELECT RepeatedField(
      AndroidJobSchedulerMetric_JobSchedulerState(
        'job_name', job_name,
        'job_id', job_id,
        'job_dur', dur,
        'package_name', package_name,
        'job_namespace', job_namespace,
        'effective_priority', effective_priority,
        'num_previous_attempts', num_previous_attempts,
        'requested_priority', requested_priority,
        'standby_bucket', standby_bucket,
        'is_periodic', is_periodic,
        'is_requested_as_user_initiated_job', is_requested_as_user_initiated_job,
        'is_running_as_user_initiated_job', is_running_as_user_initiated_job,
        'deadline_ms', deadline_ms,
        'job_start_latency_ms', job_start_latency_ms,
        'num_uncompleted_work_items', num_uncompleted_work_items,
        'charging_state', charging_state,
        'screen_state', screen_state,
        'proc_state', proc_state,
        'has_battery_not_low_constraint', has_battery_not_low_constraint,
        'has_charging_constraint', has_charging_constraint,
        'has_connectivity_constraint', has_connectivity_constraint,
        'has_content_trigger_constraint', has_content_trigger_constraint,
        'has_deadline_constraint', has_deadline_constraint,
        'has_idle_constraint', has_idle_constraint,
        'has_storage_not_low_constraint', has_storage_not_low_constraint,
        'has_timing_delay_constraint', has_timing_delay_constraint,
        'is_prefetch', is_prefetch,
        'is_requested_expedited_job', is_requested_expedited_job,
        'is_running_as_expedited_job', is_running_as_expedited_job,
        'has_flex_constraint', has_flex_constraint,
      )
    ) FROM JobConstraintsChargingScreenStates
  )
);
