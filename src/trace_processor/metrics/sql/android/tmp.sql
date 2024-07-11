INCLUDE PERFETTO MODULE counters.intervals;

SELECT RUN_METRIC('android/android_batt.sql');

CREATE OR REPLACE PERFETTO TABLE ChargingStates
AS
SELECT * FROM (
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

CREATE OR REPLACE PERFETTO TABLE ScreenStates
AS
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

CREATE VIRTUAL TABLE ChargingScreenStates
USING
  SPAN_JOIN(ChargingStates, ScreenStates);

CREATE OR REPLACE PERFETTO TABLE JobStates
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
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_requested_as_user_initiated_job')
    == 1 AS is_requested_as_user_initiated_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_running_as_user_initiated_job')
    == 1 AS is_running_as_user_initiated_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.deadline_ms') AS deadline_ms,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.delay_ms') AS delay_ms,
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

CREATE OR REPLACE PERFETTO TABLE JobStarted
AS
WITH
  cte AS (
    SELECT
      *,
      LEAD(ts, 1, TRACE_END()) OVER (PARTITION BY job_id ORDER BY ts) - ts AS dur,
      --- Filter out statsd lossy issue.
      LEAD(ts, 1) OVER (PARTITION BY job_id ORDER BY ts) IS NULL AS is_end_slice,
      LEAD(internal_stop_reason, 1, 'UNKOWN') OVER (PARTITION BY job_id ORDER BY ts) AS lead_internal_stop_reason,
      LEAD(public_stop_reason, 1, 'UNKOWN') OVER (PARTITION BY job_id ORDER BY ts) AS lead_public_stop_reason
      
    FROM JobStates
  )
SELECT
  CASE
    WHEN substr(job_name, 1, 1) = '@'
      THEN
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
FROM
  cte
WHERE
  state NOT IN ('FINISHED', 'CANCELLED', 'SCHEDULED')
  AND is_end_slice = FALSE;


CREATE OR REPLACE PERFETTO TABLE JobConstraints
AS
SELECT
  JobStarted.*,
  HASH(JobStarted.package_name || JobStarted.job_id) as hash
FROM JobStarted
LEFT JOIN JobStates
  USING (ts, job_id);


DROP TABLE IF EXISTS JobConstraintsChargingScreenStates;

CREATE VIRTUAL TABLE JobConstraintsChargingScreenStates
USING
  SPAN_JOIN(ChargingScreenStates, JobConstraints PARTITIONED hash);

SELECT
  js.job_name,
  js.job_id,
  js.dur AS job_dur,
  js.package_name,
  js.job_namespace,
  js.charging_state,
  js.screen_state,
  js.effective_priority,
  js.has_battery_not_low_constraint,
  js.has_charging_constraint,
  js.has_connectivity_constraint,
  js.has_content_trigger_constraint,
  js.has_deadline_constraint,
  js.has_idle_constraint,
  js.has_storage_not_low_constraint,
  js.has_timing_delay_constraint,
  js.is_prefetch,
  js.is_requested_expedited_job,
  js.is_running_as_expedited_job,
  js.num_previous_attempts,
  js.requested_priority,
  js.standby_bucket,
  js.is_periodic,
  js.is_requested_as_user_initiated_job,
  js.is_running_as_user_initiated_job,
  js.deadline_ms,
  js.delay_ms,
  js.job_start_latency_ms,
  js.num_uncompleted_work_items,
  js.proc_state,
  CAST((TRACE_START() / (1e9 * 60.0)) AS INTEGER) AS uptime_mins,
  js.lead_internal_stop_reason AS internal_stop_reason,
  js.lead_public_stop_reason AS public_stop_reason
FROM JobConstraintsChargingScreenStates js