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

CREATE PERFETTO TABLE _charging_states AS
  SELECT *
  FROM (
    WITH
      _counter AS (
        SELECT counter.id, ts, 0 AS track_id, value
        FROM counter
        JOIN counter_track
          ON counter_track.id = counter.track_id
        WHERE counter_track.name = 'BatteryStatus'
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

CREATE PERFETTO TABLE _screen_state_span AS
WITH screen_state AS (
  SELECT counter.id, ts, 0 AS track_id, value
  FROM counter
  JOIN counter_track ON counter_track.id = counter.track_id
  WHERE name = 'ScreenState'
)
SELECT * FROM counter_leading_intervals!(screen_state);

CREATE PERFETTO TABLE _screen_states AS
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
    FROM _screen_state_span
    UNION
    SELECT TRACE_START(), TRACE_END() - TRACE_START(), 'unknown'
    WHERE NOT EXISTS (
      SELECT * FROM _screen_state_span
    )
  );

CREATE VIRTUAL TABLE _charging_screen_states USING
SPAN_JOIN(_charging_states, _screen_states);

CREATE PERFETTO TABLE _job_states AS
SELECT
  s.ts,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.job_name') AS job_name,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.state') AS state,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.internal_stop_reason')
    AS internal_stop_reason,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.public_stop_reason')
    AS public_stop_reason,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.effective_priority')
    AS effective_priority,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_battery_not_low_constraint')
    AS has_battery_not_low_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_charging_constraint')
    AS has_charging_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_connectivity_constraint')
    AS has_connectivity_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_content_trigger_constraint')
    AS has_content_trigger_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_deadline_constraint')
    AS has_deadline_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_idle_constraint')
    AS has_idle_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_storage_not_low_constraint')
    AS has_storage_not_low_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.has_timing_delay_constraint')
    AS has_timing_delay_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_prefetch') == 1
    AS is_prefetch,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_requested_expedited_job')
    AS is_requested_expedited_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_running_as_expedited_job')
    AS is_running_as_expedited_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.job_id') AS job_id,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.num_previous_attempts')
    AS num_previous_attempts,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.requested_priority')
    AS requested_priority,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.standby_bucket')
    AS standby_bucket,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_periodic')
    AS is_periodic,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_periodic')
    AS has_flex_constraint,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_requested_as_user_initiated_job')
    AS is_requested_as_user_initiated_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.is_running_as_user_initiated_job')
    AS is_running_as_user_initiated_job,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.deadline_ms')
    AS deadline_ms,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.job_start_latency_ms')
    AS job_start_latency_ms,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.num_uncompleted_work_items')
    AS num_uncompleted_work_items,
  extract_arg(arg_set_id, 'scheduled_job_state_changed.proc_state')
    AS proc_state
FROM
  track t
JOIN slice s
  ON (s.track_id = t.id)
WHERE
  t.name = 'Statsd Atoms' AND s.name = 'scheduled_job_state_changed';

CREATE PERFETTO TABLE _job_started AS
WITH cte AS (
  SELECT
    *,
    LEAD(ts, 1, TRACE_END()) OVER (PARTITION BY job_id ORDER BY ts) - ts AS dur,
    --- Filter out statsd lossy issue.
    LEAD(ts, 1) OVER (PARTITION BY job_id ORDER BY ts) IS NULL AS is_end_slice
  FROM _job_states
)
SELECT
  CASE
    WHEN substr(job_name, 1, 1) = '@' THEN
      CASE
        WHEN substr(STR_SPLIT(job_name, '/', 1), 1, 3) = 'com'
        THEN STR_SPLIT(job_name, '/', 1)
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

CREATE PERFETTO TABLE _job_constraints AS
SELECT _job_started.*,
  HASH(_job_started.package_name || _job_started.job_id) as hash
FROM _job_started LEFT JOIN _job_states USING (ts, job_id);

CREATE VIRTUAL TABLE _job_constraints_charging_screen_states
USING
  SPAN_JOIN(_charging_screen_states, _job_constraints PARTITIONED hash);

-- Job Scheduler Constraint, Charging, and Screen State.
CREATE PERFETTO TABLE android_job_scheduler_states(
  -- Name of the job (as named by the app).
  job_name STRING,
  -- Id of job (assigned by app for T- builds and system generated in U+
  -- builds).
  job_id INT,
  -- Duration of job in ns.
  job_dur INT,
  -- Package that the job belongs (ex: associated app).
  package_name STRING,
  -- Namespace of job.
  job_namespace STRING,
  -- Device charging state during job (Charging, Discharging, Not charging,
  -- Full, Unknown).
  charging_state STRING,
  -- Device screen state during job (Screen off, Screen on, Always-on display
  -- (doze), Unknown).
  screen_state STRING,
  -- Priority at which JobScheduler ran the job.
  effective_priority INT,
  -- True if app requested job should run when the device battery is not low.
  has_battery_not_low_constraint BOOL,
  -- True if app requested job should run when the device is charging.
  has_charging_constraint BOOL,
  -- True if app requested job should run when device has connectivity.
  has_connectivity_constraint BOOL,
  -- True if app requested job should run when there is a content trigger.
  has_content_trigger_constraint BOOL,
  -- True if app requested there is a deadline by which the job should run.
  has_deadline_constraint BOOL,
  -- True if app requested job should run when device is idle.
  has_idle_constraint BOOL,
  -- True if app requested job should run when device storage is not low.
  has_storage_not_low_constraint BOOL,
  -- True if app requested job has a timing delay.
  has_timing_delay_constraint BOOL,
  -- True if app requested job should run within hours of app launch.
  is_prefetch BOOL,
  -- True if app requested that the job is run as an expedited job.
  is_requested_expedited_job BOOL,
  -- The job is run as an expedited job.
  is_running_as_expedited_job BOOL,
  -- Number of previous attempts at running job.
  num_previous_attempts INT,
  -- The requested priority at which the job should run.
  requested_priority INT,
  -- The job's standby bucket: Active, Working Set, Frequent, Rare, Never,
  -- Restricted, Exempt.
  standby_bucket STRING,
  -- Job should run in intervals.
  is_periodic BOOL,
  -- True if the job should run as a flex job.
  has_flex_constraint BOOL,
  -- True is app has requested that a job be run as a user initiated job.
  is_requested_as_user_initiated_job BOOL,
  -- True if job is running as a user initiated job.
  is_running_as_user_initiated_job BOOL,
  -- Deadline that job has requested and valid if has_deadline_constraint is
  -- true.
  deadline_ms INT,
  -- The latency in ms between when a job is scheduled and when it actually
  -- starts.
  job_start_latency_ms INT,
  -- Number of uncompleted job work items.
  num_uncompleted_work_items INT,
  -- Process state of the process responsible for running the job.
  proc_state STRING
) AS
SELECT
  job_name,
  job_id,
  dur AS job_dur,
  package_name,
  job_namespace,
  charging_state,
  screen_state,
  effective_priority,
  has_battery_not_low_constraint,
  has_charging_constraint,
  has_connectivity_constraint,
  has_content_trigger_constraint,
  has_deadline_constraint,
  has_idle_constraint,
  has_storage_not_low_constraint,
  has_timing_delay_constraint,
  is_prefetch,
  is_requested_expedited_job,
  is_running_as_expedited_job,
  num_previous_attempts,
  requested_priority,
  standby_bucket,
  is_periodic,
  has_flex_constraint,
  is_requested_as_user_initiated_job,
  is_running_as_user_initiated_job,
  deadline_ms,
  job_start_latency_ms,
  num_uncompleted_work_items,
  proc_state
FROM _job_constraints_charging_screen_states;
