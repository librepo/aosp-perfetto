CREATE PERFETTO VIEW sched_with_thread_process (
  --  Unique identifier for this scheduling slice (Running period).
  id ID(sched.id),
  -- The timestamp at the start of the Running period.
  ts TIMESTAMP,
  -- The duration of the Running period.
  dur DURATION,
  -- Unique identifier of the thread that was running.
  utid JOINID(thread.id),
  -- Name of the thread that was running.
  thread_name STRING,
  -- Unique identifier of the process that the thread belongs to.
  upid JOINID(process.id),
  -- Name of the process that the thread belongs to.
  process_name STRING,
  -- The CPU that the slice executed on (meaningful only in single machine
  -- traces). For multi-machine, join with the `cpu` table on `ucpu` to get the
  -- CPU identifier of each machine.
  cpu LONG,
  -- A string representing the scheduling state of the kernel thread at the end
  -- of the slice.  The individual characters in the string mean the following:
  -- R (runnable), S (awaiting a wakeup), D (in an uninterruptible sleep), T
  -- (suspended), t (being traced), X (exiting), P (parked), W (waking), I
  -- (idle), N (not contributing to the load average), K (wakeable on fatal
  -- signals) and Z (zombie, awaiting cleanup).
  end_state STRING,
  -- The kernel priority that the thread ran at.
  priority LONG
) AS
SELECT
  sched.id,
  sched.ts,
  sched.dur,
  utid,
  upid,
  thread.name AS thread_name,
  process.name AS process_name,
  sched.cpu,
  sched.end_state,
  sched.priority
FROM sched
JOIN thread
  USING (utid)
LEFT JOIN process
  USING (upid);
