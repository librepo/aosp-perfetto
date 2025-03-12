INCLUDE PERFETTO MODULE linux.memory.general;

CREATE PERFETTO TABLE android_gpu_memory_per_process (
  -- Timestamp
  ts TIMESTAMP,
  -- Duration
  dur DURATION,
  -- Upid of the process
  upid JOINID(process.id),
  -- GPU memory
  gpu_memory LONG
) AS
SELECT
  ts,
  dur,
  upid,
  cast_int!(value) AS gpu_memory
FROM _all_counters_per_process
WHERE
  name = 'GPU Memory';
