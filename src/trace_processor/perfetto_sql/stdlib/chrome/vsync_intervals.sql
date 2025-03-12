CREATE PERFETTO TABLE chrome_vsync_intervals (
  -- Slice id of the vsync slice.
  slice_id LONG,
  -- Timestamp of the vsync slice.
  ts TIMESTAMP,
  -- Duration of the vsync slice.
  dur DURATION,
  -- Track id of the vsync slice.
  track_id LONG,
  -- Duration until next vsync arrives.
  time_to_next_vsync LONG
) AS
SELECT
  slice_id,
  ts,
  dur,
  track_id,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS time_to_next_vsync
FROM slice
WHERE
  name = "VSync"
ORDER BY
  track_id,
  ts;

CREATE PERFETTO FUNCTION chrome_calculate_avg_vsync_interval(
    -- Interval start time.
    begin_ts TIMESTAMP,
    -- Interval end time.
    end_ts TIMESTAMP
)
-- The average vsync interval on this time segment
-- or 1.6e+7, if trace doesn't contain the VSync TraceEvent.
RETURNS DOUBLE AS
SELECT
  coalesce(
    (
      SELECT
        cast_double!(AVG(time_to_next_vsync))
      FROM chrome_vsync_intervals AS in_query
      WHERE
        NOT time_to_next_vsync IS NULL AND in_query.ts > $begin_ts AND in_query.ts < $end_ts
    ),
    1e+9 / 60
  );
