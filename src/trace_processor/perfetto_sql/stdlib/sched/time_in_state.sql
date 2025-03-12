INCLUDE PERFETTO MODULE intervals.intersect;

CREATE PERFETTO TABLE sched_time_in_state_for_thread (
  -- Utid of the thread.
  utid JOINID(thread.id),
  -- Total runtime of thread.
  total_runtime LONG,
  -- One of the scheduling states of kernel thread.
  state STRING,
  -- Total time spent in the scheduling state.
  time_in_state LONG,
  -- Percentage of time thread spent in scheduling state in [0-100] range.
  percentage_in_state LONG
) AS
WITH
  total_dur AS (
    SELECT
      utid,
      sum(dur) AS sum_dur
    FROM thread_state
    GROUP BY
      1
  ),
  summed AS (
    SELECT
      utid,
      state,
      sum(dur) AS time_in_state
    FROM thread_state
    GROUP BY
      1,
      2
  )
SELECT
  utid,
  sum_dur AS total_runtime,
  state,
  time_in_state,
  (
    time_in_state * 100
  ) / (
    sum_dur
  ) AS percentage_in_state
FROM summed
JOIN total_dur
  USING (utid);

CREATE PERFETTO MACRO _case_for_state(
    state Expr
)
RETURNS Expr AS
max(CASE WHEN state = $state THEN percentage_in_state END);

CREATE PERFETTO TABLE sched_percentage_of_time_in_state (
  -- Utid of the thread.
  utid JOINID(thread.id),
  -- Percentage of time thread spent in running ('Running') state in [0, 100]
  -- range.
  running LONG,
  -- Percentage of time thread spent in runnable ('R') state in [0, 100]
  -- range.
  runnable LONG,
  -- Percentage of time thread spent in preempted runnable ('R+') state in
  -- [0, 100] range.
  runnable_preempted LONG,
  -- Percentage of time thread spent in sleeping ('S') state in [0, 100] range.
  sleeping LONG,
  -- Percentage of time thread spent in uninterruptible sleep ('D') state in
  -- [0, 100] range.
  uninterruptible_sleep LONG,
  -- Percentage of time thread spent in other ('T', 't', 'X', 'Z', 'x', 'I',
  -- 'K', 'W', 'P', 'N') states in [0, 100] range.
  other LONG
) AS
SELECT
  utid,
  _case_for_state!('Running') AS running,
  _case_for_state!('R') AS runnable,
  _case_for_state!('R+') AS runnable_preempted,
  _case_for_state!('S') AS sleeping,
  _case_for_state!('D') AS uninterruptible_sleep,
  sum(
    CASE
      WHEN state IN ('T', 't', 'X', 'Z', 'x', 'I', 'K', 'W', 'P', 'N')
      THEN time_in_state
    END
  ) * 100 / total_runtime AS other
FROM sched_time_in_state_for_thread
GROUP BY
  utid;

CREATE PERFETTO FUNCTION sched_time_in_state_for_thread_in_interval(
    -- The start of the interval.
    ts TIMESTAMP,
    -- The duration of the interval.
    dur DURATION,
    -- The utid of the thread.
    utid JOINID(thread.id)
)
RETURNS TABLE (
  -- The scheduling state (from the `thread_state` table).
  --
  -- Use the `sched_state_to_human_readable_string` function in the `sched`
  -- package to get full name.
  state STRING,
  -- A (posssibly NULL) boolean indicating, if the device was in uninterruptible
  -- sleep, if it was an IO sleep.
  io_wait BOOL,
  -- If the `state` is uninterruptible sleep, `io_wait` indicates if it was
  -- an IO sleep. Will be null if `state` is *not* uninterruptible sleep or if
  -- we cannot tell if it was an IO sleep or not.
  --
  -- Only available on Android when
  -- `sched/sched_blocked_reason` ftrace tracepoint is enabled.
  blocked_function LONG,
  -- The duration of time the threads slice spent for each
  -- (state, io_wait, blocked_function) tuple.
  dur DURATION
) AS
SELECT
  state,
  io_wait,
  blocked_function,
  sum(ii.dur) AS dur
FROM thread_state
JOIN (
  SELECT
    *
  FROM _interval_intersect_single!(
    $ts, $dur,
    (
      SELECT id, ts, dur
      FROM thread_state
      WHERE utid = $utid AND dur > 0
    )
  )
) AS ii
  USING (id)
GROUP BY
  1,
  2,
  3
ORDER BY
  4 DESC;

CREATE PERFETTO FUNCTION sched_time_in_state_and_cpu_for_thread_in_interval(
    -- The start of the interval.
    ts TIMESTAMP,
    -- The duration of the interval.
    dur DURATION,
    -- The utid of the thread.
    utid JOINID(thread.id)
)
RETURNS TABLE (
  -- Thread state (from the `thread_state` table).
  -- Use `sched_state_to_human_readable_string` function to get full name.
  state STRING,
  -- A (posssibly NULL) boolean indicating, if the device was in uninterruptible
  -- sleep, if it was an IO sleep.
  io_wait BOOL,
  -- Id of the CPU.
  cpu LONG,
  -- Some states can specify the blocked function. Usually NULL.
  blocked_function LONG,
  -- Total time spent with this state, cpu and blocked function.
  dur DURATION
) AS
SELECT
  state,
  io_wait,
  cpu,
  blocked_function,
  sum(ii.dur) AS dur
FROM thread_state
JOIN (
  SELECT
    *
  FROM _interval_intersect_single!(
    $ts, $dur,
    (SELECT id, ts, dur
    FROM thread_state
    WHERE utid = $utid AND dur > 0))
) AS ii
  USING (id)
GROUP BY
  1,
  2,
  3,
  4
ORDER BY
  5 DESC;

CREATE PERFETTO FUNCTION sched_time_in_state_for_cpu_in_interval(
    -- CPU id.
    cpu LONG,
    -- Interval start.
    ts TIMESTAMP,
    -- Interval duration.
    dur LONG
)
RETURNS TABLE (
  -- End state. From `sched.end_state`.
  end_state STRING,
  -- Duration in state.
  dur LONG
) AS
WITH
  sched_for_cpu AS (
    SELECT
      id,
      ts,
      dur
    FROM sched
    WHERE
      cpu = $cpu AND dur != -1
  )
SELECT
  end_state,
  sum(ii.dur) AS dur
FROM sched
JOIN _interval_intersect_single!($ts, $dur, sched_for_cpu) AS ii
  USING (id)
GROUP BY
  end_state;
