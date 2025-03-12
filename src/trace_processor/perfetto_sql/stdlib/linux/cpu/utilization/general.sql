INCLUDE PERFETTO MODULE linux.cpu.frequency;

CREATE PERFETTO FUNCTION _partition_start(
    ts TIMESTAMP,
    size LONG
)
RETURNS LONG AS
-- Division of two ints would result in floor(ts/size).
SELECT
  (
    $ts / $size
  ) * $size;

CREATE PERFETTO FUNCTION _partition_count(
    size LONG
)
RETURNS LONG AS
SELECT
  (
    _partition_start(trace_end(), $size) - _partition_start(trace_start(), $size)
  ) / $size + 1;

CREATE PERFETTO FUNCTION _partitions(
    size LONG
)
RETURNS TABLE (
  ts TIMESTAMP,
  ts_end LONG
) AS
WITH
  no_ends AS (
    SELECT
      _partition_start(trace_start(), $size) + (
        id * $size
      ) AS ts
    -- We are using the sched table for source of ids. If the table is too small
    -- for specified size, the results would be invalid none the less.
    FROM sched
    LIMIT _partition_count($size)
  )
SELECT
  ts,
  ts + $size AS ts_end
FROM no_ends;

CREATE PERFETTO MACRO _interval_partitions(
    -- Requires |ts| and |ts_end| columns.
    partitions TableOrSubquery,
    -- Requires |ts| and |ts_end| column.
    intervals TableOrSubquery
)
RETURNS TableOrSubquery AS
(
  SELECT
    p.ts AS partition_ts,
    iif(i.ts_end < p.ts_end, i.ts_end, p.ts_end) AS ts_end,
    iif(i.ts < p.ts, p.ts, i.ts) AS ts
  FROM $intervals AS i
  JOIN $partitions AS p
    ON (
      p.ts <= i.ts AND i.ts < p.ts_end
    )
);

CREATE PERFETTO MACRO _cpu_avg_utilization_per_period(
    -- Length of the period on which utilization should be averaged.
    interval Expr,
    -- Either sched table or its filtered down version.
    sched_table TableOrSubquery
)
-- The returned table has the schema (ts TIMESTAMP, utilization DOUBLE,
-- unnormalized_utilization DOUBLE).
RETURNS TableOrSubquery AS
(
  SELECT
    partition_ts AS ts,
    sum(ts_end - ts) / (
      cast_double!($interval) * (
        SELECT
          max(cpu) + 1
        FROM sched
      )
    ) AS utilization,
    sum(ts_end - ts) / cast_double!($interval) AS unnormalized_utilization
  FROM _interval_partitions!(_partitions($interval), $sched_table)
  GROUP BY
    1
);

CREATE PERFETTO VIEW _cpu_freq_for_metrics AS
SELECT
  id,
  ts,
  dur,
  cpu,
  ucpu,
  freq
FROM cpu_frequency_counters
WHERE
  freq IS NOT NULL;

CREATE PERFETTO VIEW _sched_without_id AS
SELECT
  ts,
  dur,
  utid,
  ucpu
FROM sched
WHERE
  NOT utid IN (
    SELECT
      utid
    FROM thread
    WHERE
      is_idle
  ) AND dur != -1;

CREATE VIRTUAL TABLE _cpu_freq_per_thread_span_join USING SPAN_LEFT_JOIN (
    _sched_without_id PARTITIONED ucpu,
    _cpu_freq_for_metrics PARTITIONED ucpu);

CREATE PERFETTO TABLE _cpu_freq_per_thread_no_id AS
SELECT
  *
FROM _cpu_freq_per_thread_span_join;

CREATE PERFETTO VIEW _cpu_freq_per_thread AS
SELECT
  _auto_id AS id,
  ts,
  dur,
  ucpu,
  cpu,
  utid,
  freq,
  id AS counter_id
FROM _cpu_freq_per_thread_no_id;
