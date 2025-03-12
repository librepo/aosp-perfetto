INCLUDE PERFETTO MODULE linux.cpu.utilization.general;

INCLUDE PERFETTO MODULE time.conversion;

INCLUDE PERFETTO MODULE intervals.intersect;

INCLUDE PERFETTO MODULE slices.with_context;

CREATE PERFETTO TABLE cpu_cycles_per_thread_slice (
  -- Id of a slice.
  id JOINID(slice.id),
  -- Name of the slice.
  name STRING,
  -- Id of the thread the slice is running on.
  utid JOINID(thread.id),
  -- Name of the thread.
  thread_name STRING,
  -- Id of the process the slice is running on.
  upid JOINID(process.id),
  -- Name of the process.
  process_name STRING,
  -- Sum of CPU millicycles. Null if frequency couldn't be fetched for any
  -- period during the runtime of the slice.
  millicycles LONG,
  -- Sum of CPU megacycles. Null if frequency couldn't be fetched for any
  -- period during the runtime of the slice.
  megacycles LONG
) AS
WITH
  intersected AS (
    SELECT
      id_0 AS slice_id,
      ii.utid,
      sum(ii.dur) AS dur,
      cast_int!(SUM(ii.dur * freq / 1000)) AS millicycles,
      cast_int!(SUM(ii.dur * freq / 1000) / 1e9) AS megacycles
    FROM _interval_intersect!(
    ((SELECT * FROM thread_slice WHERE dur > 0 AND utid > 0),
    _cpu_freq_per_thread), (utid)) AS ii
    JOIN _cpu_freq_per_thread AS f
      ON f.id = ii.id_1
    WHERE
      freq IS NOT NULL
    GROUP BY
      slice_id
  )
SELECT
  id,
  ts.name,
  ts.utid,
  ts.thread_name,
  ts.upid,
  ts.process_name,
  millicycles,
  megacycles
FROM thread_slice AS ts
LEFT JOIN intersected
  ON slice_id = ts.id AND ts.dur = intersected.dur;

CREATE PERFETTO FUNCTION cpu_cycles_per_thread_slice_in_interval(
    -- Start of the interval.
    ts TIMESTAMP,
    -- Duration of the interval.
    dur DURATION
)
RETURNS TABLE (
  -- Thread slice.
  id JOINID(slice.id),
  -- Name of the slice.
  name STRING,
  -- Thread the slice is running on.
  utid JOINID(thread.id),
  -- Name of the thread.
  thread_name STRING,
  -- Process the slice is running on.
  upid JOINID(process.id),
  -- Name of the process.
  process_name STRING,
  -- Sum of CPU millicycles. Null if frequency couldn't be fetched for any
  -- period during the runtime of the slice.
  millicycles LONG,
  -- Sum of CPU megacycles. Null if frequency couldn't be fetched for any
  -- period during the runtime of the slice.
  megacycles LONG
) AS
WITH
  cut_thread_slice AS (
    SELECT
      id,
      ii.ts,
      ii.dur,
      thread_slice.*
    FROM _interval_intersect_single!(
    $ts, $dur,
    (SELECT * FROM thread_slice WHERE dur > 0 AND utid > 0)) AS ii
    JOIN thread_slice
      USING (id)
  ),
  intersected AS (
    SELECT
      id_0 AS slice_id,
      ii.utid,
      sum(ii.dur) AS dur,
      cast_int!(SUM(ii.dur * freq / 1000)) AS millicycles,
      cast_int!(SUM(ii.dur * freq / 1000) / 1e9) AS megacycles
    FROM _interval_intersect!(
    (cut_thread_slice, _cpu_freq_per_thread), (utid)) AS ii
    JOIN _cpu_freq_per_thread AS f
      ON f.id = ii.id_1
    WHERE
      freq IS NOT NULL
    GROUP BY
      slice_id
  )
SELECT
  id,
  ts.name,
  ts.utid,
  ts.thread_name,
  ts.upid,
  ts.process_name,
  millicycles,
  megacycles
FROM cut_thread_slice AS ts
LEFT JOIN intersected
  ON slice_id = ts.id AND ts.dur = intersected.dur;
