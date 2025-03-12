CREATE PERFETTO FUNCTION android_standardize_thread_name(
    -- The full android thread name to be processed.
    thread_name STRING
)
-- Simplified name
RETURNS STRING AS
SELECT
  CASE
    WHEN $thread_name GLOB 'kworker/*'
    THEN 'kworker'
    ELSE str_split(str_split(str_split(str_split($thread_name, "-", 0), "[", 0), ":", 0), " ", 0)
  END;

CREATE PERFETTO FUNCTION _android_thread_creation_spam(
    -- Minimum duration between creating and destroying a thread before their the
    -- thread creation event is considered. If NULL, considers all thread creations.
    min_thread_dur DOUBLE,
    -- Sliding window duration for counting the thread creations. Each window
    -- starts at the first thread creation per <process, thread_name_prefix>.
    sliding_window_dur DOUBLE
)
RETURNS TABLE (
  -- Process name creating threads.
  process_name STRING,
  -- Process pid creating threads.
  pid LONG,
  -- String prefix of thread names created.
  thread_name_prefix STRING,
  -- Max number of threads created within a time window.
  max_count_per_sec LONG
) AS
WITH
  x AS (
    SELECT
      pid,
      upid,
      android_standardize_thread_name(thread.name) AS thread_name_prefix,
      process.name AS process_name,
      count(thread.start_ts) OVER (PARTITION BY upid, thread.name ORDER BY thread.start_ts RANGE BETWEEN CURRENT ROW AND cast_int!($sliding_window_dur) FOLLOWING) AS count
    FROM thread
    JOIN process
      USING (upid)
    WHERE
      (
        $min_thread_dur AND (
          thread.end_ts - thread.start_ts
        ) <= $min_thread_dur
      )
      OR $min_thread_dur IS NULL
  )
SELECT
  process_name,
  pid,
  thread_name_prefix,
  max(count) AS max_count_per_sec
FROM x
GROUP BY
  upid,
  thread_name_prefix
HAVING
  max_count_per_sec > 0
ORDER BY
  count DESC;
