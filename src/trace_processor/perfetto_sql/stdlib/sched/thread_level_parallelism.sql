INCLUDE PERFETTO MODULE intervals.overlap;

CREATE PERFETTO TABLE sched_runnable_thread_count (
  -- Timestamp when the runnable thread count changed to the current value.
  ts TIMESTAMP,
  -- Number of runnable threads, covering the range from this timestamp to the
  -- next row's timestamp.
  runnable_thread_count LONG
) AS
WITH
  runnable AS (
    SELECT
      ts,
      dur
    FROM thread_state
    WHERE
      state = 'R'
  )
SELECT
  ts,
  value AS runnable_thread_count
FROM intervals_overlap_count!(runnable, ts, dur)
ORDER BY
  ts;

CREATE PERFETTO TABLE sched_uninterruptible_sleep_thread_count (
  -- Timestamp when the thread count changed to the current value.
  ts TIMESTAMP,
  -- Number of threads in uninterrutible sleep, covering the range from this timestamp to the
  -- next row's timestamp.
  uninterruptible_sleep_thread_count LONG
) AS
WITH
  uninterruptible_sleep AS (
    SELECT
      ts,
      dur
    FROM thread_state
    WHERE
      state = 'D'
  )
SELECT
  ts,
  value AS uninterruptible_sleep_thread_count
FROM intervals_overlap_count!(uninterruptible_sleep, ts, dur)
ORDER BY
  ts;

CREATE PERFETTO TABLE sched_active_cpu_count (
  -- Timestamp when the number of active CPU changed.
  ts TIMESTAMP,
  -- Number of active CPUs, covering the range from this timestamp to the next
  -- row's timestamp.
  active_cpu_count LONG
) AS
WITH
  -- Filter sched events corresponding to running tasks.
  -- thread(s) with is_idle = 1 are the swapper threads / idle tasks.
  tasks AS (
    SELECT
      ts,
      dur
    FROM sched
    WHERE
      NOT utid IN (
        SELECT
          utid
        FROM thread
        WHERE
          is_idle
      )
  )
SELECT
  ts,
  value AS active_cpu_count
FROM intervals_overlap_count!(tasks, ts, dur)
ORDER BY
  ts;
