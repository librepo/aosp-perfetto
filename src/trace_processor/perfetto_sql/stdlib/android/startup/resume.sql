INCLUDE PERFETTO MODULE common.slices;
-- Note to ccraik: see frame time section below for the implementation of this.
INCLUDE PERFETTO MODULE android.frames;

INSERT INTO internal_all_startups
-- Warm and cold starts only are based on the launching slice
WITH warm_and_cold AS (
  SELECT
    le.ts,
    le.ts_end AS ts_end,
    package_name AS package
  FROM internal_startup_events le
),
-- Hot starts don’t have a launching slice so we use activityResume as a proxy.
-- Note that this implementation will also count warm and cold starts but
-- we will remove thos below.
maybe_hot AS (
  SELECT
    sl.ts,
    rs.ts_end AS ts_end,
    -- We use the process name as the package as we have no better option.
    process_name AS package
  FROM thread_slice sl
  JOIN get_next_render_slice(sl.ts) rs
  WHERE name = 'activityResume'
),
all AS (
  SELECT * FROM warm_and_cold
  UNION ALL
  SELECT * FROM hot
  -- Remove any launches here where the activityResume slices happens during
  -- a warm/cold startup.
  WHERE le.ts NOT IN (SELECT ts FROM warm_and_cold)
)
SELECT
  "maxsdk28",
  ROW_NUMBER() OVER(ORDER BY ts) AS startup_id,
  *,
  ts_end - ts AS dur,
  NULL AS startup_type
FROM all le
