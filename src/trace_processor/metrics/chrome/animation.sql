-- First create slices of time when there's no animation as indicated by a large
-- gap between vsync events (since it's easier to find gaps than runs of
-- adjacent vsyncs).

-- Mark any large gaps between vsyncs.
-- The value in "present" doesn't mean anything. It's just there to be a
-- non-NULL value so the later SPAN_JOIN can find the set-difference.
DROP VIEW IF EXISTS not_animating_slices;
CREATE VIEW not_animating_slices AS
SELECT ts + 50000000 AS ts,
  gap_to_next_vsync - 100000000 AS dur, 1 AS present
FROM (SELECT name,
    ts,
    lead(ts) OVER () - ts AS gap_to_next_vsync,
    dur
  FROM slice
  WHERE name = "VSync")
WHERE gap_to_next_vsync > 200000000
UNION
-- Insert a slice between start_ts and the first vsync (or the end of the trace
-- if there are none). 
-- TODO(delphick): If there is a slice within 100ms of start_ts, this will
-- insert a slice of negative duration at start_ts. I think this is removed by
-- span_join but needs checking.
SELECT start_ts AS ts,
  COALESCE(MIN(ts) - start_ts - 100000000, end_ts - start_ts) AS dur,
  1
FROM trace_bounds,
  slice
WHERE name = "VSync"
UNION
-- Insert a slice between the last vsync and end_ts
SELECT last_vsync AS ts,
  end_ts - last_vsync AS dur,
  1
FROM (
    SELECT MAX(ts) + 100000000 AS last_vsync
    FROM slice
    WHERE name = "VSync"
  ),
  trace_bounds
WHERE last_vsync < end_ts;
