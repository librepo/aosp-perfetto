CREATE PERFETTO FUNCTION sched_state_to_human_readable_string(
    -- An individual character string representing the scheduling state of the
    -- kernel thread at the end of the slice.
    short_name STRING
)
-- Humanly readable string representing the scheduling state of the kernel
-- thread. The individual characters in the string mean the following: R
-- (runnable), S (awaiting a wakeup), D (in an uninterruptible sleep), T
-- (suspended), t (being traced), X (exiting), P (parked), W (waking), I
-- (idle), N (not contributing to the load average), K (wakeable on fatal
-- signals) and Z (zombie, awaiting cleanup).
RETURNS STRING AS
SELECT
  CASE $short_name
    WHEN 'Running'
    THEN 'Running'
    WHEN 'R'
    THEN 'Runnable'
    WHEN 'R+'
    THEN 'Runnable (Preempted)'
    WHEN 'S'
    THEN 'Sleeping'
    WHEN 'D'
    THEN 'Uninterruptible Sleep'
    WHEN 'T'
    THEN 'Stopped'
    WHEN 't'
    THEN 'Traced'
    WHEN 'X'
    THEN 'Exit (Dead)'
    WHEN 'Z'
    THEN 'Exit (Zombie)'
    WHEN 'x'
    THEN 'Task Dead'
    WHEN 'I'
    THEN 'Idle'
    WHEN 'K'
    THEN 'Wakekill'
    WHEN 'W'
    THEN 'Waking'
    WHEN 'P'
    THEN 'Parked'
    WHEN 'N'
    THEN 'No Load'
    -- ETW SPECIFIC STATES
    WHEN 'Stand By'
    THEN 'Stand By'
    WHEN 'Initialized'
    THEN 'Initialized'
    WHEN 'Waiting'
    THEN 'Waiting'
    WHEN 'Transition'
    THEN 'Transition'
    WHEN 'Deferred Ready'
    THEN 'Deferred Ready'
    ELSE $short_name
  END;

CREATE PERFETTO FUNCTION sched_state_io_to_human_readable_string(
    -- An individual character string representing the scheduling state of the
    -- kernel thread at the end of the slice.
    sched_state STRING,
    -- A (posssibly NULL) boolean indicating, if the device was in uninterruptible
    -- sleep, if it was an IO sleep.
    io_wait BOOL
)
-- A human readable string with information about the scheduling state and IO wait.
RETURNS STRING AS
SELECT
  printf(
    '%s%s',
    sched_state_to_human_readable_string($sched_state),
    CASE $io_wait WHEN 1 THEN ' (IO)' WHEN 0 THEN ' (non-IO)' ELSE '' END
  );
