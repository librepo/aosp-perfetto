CREATE PERFETTO VIEW android_battery_charge (
  -- Timestamp.
  ts TIMESTAMP,
  -- Current average micro ampers.
  current_avg_ua DOUBLE,
  -- Current capacity percentage.
  capacity_percent DOUBLE,
  -- Current charge in micro ampers.
  charge_uah DOUBLE,
  -- Current micro ampers.
  current_ua DOUBLE,
  -- Current voltage in micro volts.
  voltage_uv DOUBLE,
  -- Current energy counter in microwatt-hours(µWh).
  energy_counter_uwh DOUBLE
) AS
SELECT
  all_ts.ts,
  current_avg_ua,
  capacity_percent,
  charge_uah,
  current_ua,
  voltage_uv,
  energy_counter_uwh
FROM (
  SELECT DISTINCT
    (
      ts
    ) AS ts
  FROM counter AS c
  JOIN counter_track AS t
    ON c.track_id = t.id
  WHERE
    name GLOB 'batt.*'
) AS all_ts
LEFT JOIN (
  SELECT
    ts,
    value AS current_avg_ua
  FROM counter AS c
  JOIN counter_track AS t
    ON c.track_id = t.id
  WHERE
    name = 'batt.current.avg_ua'
)
  USING (ts)
LEFT JOIN (
  SELECT
    ts,
    value AS capacity_percent
  FROM counter AS c
  JOIN counter_track AS t
    ON c.track_id = t.id
  WHERE
    name = 'batt.capacity_pct'
)
  USING (ts)
LEFT JOIN (
  SELECT
    ts,
    value AS charge_uah
  FROM counter AS c
  JOIN counter_track AS t
    ON c.track_id = t.id
  WHERE
    name = 'batt.charge_uah'
)
  USING (ts)
LEFT JOIN (
  SELECT
    ts,
    value AS current_ua
  FROM counter AS c
  JOIN counter_track AS t
    ON c.track_id = t.id
  WHERE
    name = 'batt.current_ua'
)
  USING (ts)
LEFT JOIN (
  SELECT
    ts,
    value AS voltage_uv
  FROM counter AS c
  JOIN counter_track AS t
    ON c.track_id = t.id
  WHERE
    name = 'batt.voltage_uv'
)
  USING (ts)
LEFT JOIN (
  SELECT
    ts,
    value AS energy_counter_uwh
  FROM counter AS c
  JOIN counter_track AS t
    ON c.track_id = t.id
  WHERE
    name = 'batt.energy_counter_uwh'
)
  USING (ts)
ORDER BY
  ts;
