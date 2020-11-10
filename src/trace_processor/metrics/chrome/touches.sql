CREATE TABLE touches AS
SELECT name,
       ts,
       lead(ts) OVER () - ts AS gap_to_next_touch,
       dur
FROM   slice
WHERE  name LIKE "InputLatency::%";
	
INSERT INTO debug_slices
SELECT NULL,
       "Not touching",
       ts,
       dur,
       1
FROM (
-- mark any large gaps between touches
SELECT ts + 50000000 AS ts,
       gap_to_next_touch - 100000000 AS dur
FROM   touches
WHERE  gap_to_next_touch > 200000000
UNION
-- pad up to the first touch if there is one and it's not at the very start
SELECT start_ts AS ts,
       start_touch - start_ts AS dur
FROM   trace_bounds, (SELECT MIN(ts) - 100000000 AS start_touch FROM touches)
WHERE  start_ts < start_touch
UNION
-- pad after the last touch if there is one and it's not at the very end
SELECT end_touch AS ts,
       end_ts - end_touch AS dur
FROM   trace_bounds, (SELECT MAX(ts) + 100000000 AS end_touch FROM touches)
WHERE  end_touch < end_ts
UNION
-- mark the whole range if there are no touches
SELECT start_ts AS ts,
       end_ts - start_ts AS dur
FROM   trace_bounds
WHERE  (SELECT COUNT(1) FROM touches) == 0
);
