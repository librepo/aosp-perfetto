CREATE PERFETTO FUNCTION _get_rate(
    event STRING
)
RETURNS TABLE (
  ts TIMESTAMP,
  dur DURATION,
  access_rate LONG
) AS
SELECT
  ts,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  -- Rate of event accesses in a section (i.e. count / dur).
  value / (
    lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts
  ) AS access_rate
FROM counter AS c
JOIN counter_track AS t
  ON c.track_id = t.id
WHERE
  t.name = $event;

CREATE PERFETTO TABLE _arm_l3_miss_rate AS
SELECT
  ts,
  dur,
  access_rate AS l3_miss_rate
FROM _get_rate("arm_dsu_0/bus_access/_cpu0");

CREATE PERFETTO TABLE _arm_l3_hit_rate AS
SELECT
  ts,
  dur,
  access_rate AS l3_hit_rate
FROM _get_rate("arm_dsu_0/l3d_cache/_cpu0");
