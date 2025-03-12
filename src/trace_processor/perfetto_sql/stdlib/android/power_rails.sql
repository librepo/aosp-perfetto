INCLUDE PERFETTO MODULE counters.intervals;

INCLUDE PERFETTO MODULE time.conversion;

CREATE PERFETTO TABLE android_power_rails_counters (
  -- `counter.id`
  id LONG,
  -- Timestamp of the energy measurement.
  ts TIMESTAMP,
  -- Time until the next energy measurement.
  dur DURATION,
  -- Power rail name. Alias of `counter_track.name`.
  power_rail_name STRING,
  -- Raw power rail name.
  raw_power_rail_name STRING,
  -- Energy accumulated by this rail since boot in microwatt-seconds
  -- (uWs) (AKA micro-joules). Alias of `counter.value`.
  energy_since_boot DOUBLE,
  -- Energy accumulated by this rail at next energy measurement in
  -- microwatt-seconds (uWs) (AKA micro-joules). Alias of `counter.value` of
  -- the next meaningful (with value change) counter value.
  energy_since_boot_at_end DOUBLE,
  -- Average power in mW (milliwatts) over between ts and the next energy
  -- measurement.
  average_power DOUBLE,
  -- The change of energy accumulated by this rails since the last
  -- measurement in microwatt-seconds (uWs) (AKA micro-joules).
  energy_delta DOUBLE,
  -- Power rail track id. Alias of `counter_track.id`.
  track_id JOINID(track.id),
  -- DEPRECATED. Use `energy_since_boot` instead.
  value DOUBLE
) AS
WITH
  counter_table AS (
    SELECT
      c.*
    FROM counter AS c
    JOIN counter_track AS t
      ON c.track_id = t.id
    WHERE
      name GLOB 'power.*'
  )
SELECT
  c.id,
  c.ts,
  c.dur,
  t.name AS power_rail_name,
  extract_arg(source_arg_set_id, 'raw_name') AS raw_power_rail_name,
  c.value AS energy_since_boot,
  c.next_value AS energy_since_boot_at_end,
  1e6 * (
    c.delta_value / c.dur
  ) AS average_power,
  c.delta_value AS energy_delta,
  c.track_id,
  c.value
FROM counter_leading_intervals!(counter_table) AS c
JOIN counter_track AS t
  ON c.track_id = t.id;
