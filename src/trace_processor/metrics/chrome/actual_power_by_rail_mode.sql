--
-- Copyright 2020 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the 'License');
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an 'AS IS' BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.
--

SELECT RUN_METRIC('chrome/rail_modes.sql');
SELECT RUN_METRIC('chrome/chrome_processes.sql');

-- Stolen from chromium/src/tools/perf/core/tbmv3/metrics/power_rails_metric.sql
CREATE TABLE IF NOT EXISTS power_counters (name TEXT UNIQUE, subsystem TEXT);

INSERT OR IGNORE INTO power_counters
VALUES ('power.VPH_PWR_S5C_S6C_uws', 'cpu_big'),
  ('power.VPH_PWR_S4C_uws', 'cpu_little'),
  ('power.VPH_PWR_S2C_S3C_uws', 'soc'),
  ('power.VPH_PWR_OLED_uws', 'display'),
  ('power.PPVAR_VPH_PWR_S1A_S9A_S10A_uws', 'soc'),
  ('power.PPVAR_VPH_PWR_S2A_S3A_uws', 'cpu_big'),
  ('power.PPVAR_VPH_PWR_S1C_uws', 'cpu_little'),
  ('power.WCN3998_VDD13 [from PP1304_L2C]_uws', 'wifi'),
  ('power.PPVAR_VPH_PWR_WLAN_uws', 'wifi'),
  ('power.PPVAR_VPH_PWR_OLED_uws', 'display'),
  ('power.PPVAR_VPH_PWR_QTM525_uws', 'cellular'),
  ('power.PPVAR_VPH_PWR_RF_uws', 'cellular');

CREATE VIEW IF NOT EXISTS drain_in_watts AS
SELECT name,
  ts,
  LEAD(ts) OVER (
    PARTITION BY track_id
    ORDER BY ts
  ) - ts AS dur,
  CASE
    WHEN LEAD(value) OVER (
      PARTITION BY track_id
      ORDER BY ts
    ) >= value THEN (
      LEAD(value) OVER (
        PARTITION BY track_id
        ORDER BY ts
      ) - value
    )
    ELSE LEAD(value) OVER (
      PARTITION BY track_id
      ORDER BY ts
    )
  END / (
    LEAD(ts) OVER (
      PARTITION BY track_id
      ORDER BY ts
    ) - ts
  ) * 1e3 AS drain_w
FROM counter
  JOIN counter_track ON (counter.track_id = counter_track.id)
WHERE counter_track.type = 'counter_track'
  AND name LIKE "power.%";

-- Borrowing ends here
CREATE VIRTUAL TABLE IF NOT EXISTS real_rail_power USING span_join(combined_overall_rail_slices, drain_in_watts);

-- Actual power usage for chrome across the RAIL mode slices contained in
-- combined_overall_rail_slices broken down by subsystem.
CREATE VIEW IF NOT EXISTS real_power_by_rail_mode AS
SELECT s.id,
  ts,
  dur,
  rail_mode,
  subsystem,
  joules,
  joules / dur * 1e9 AS drain_w
FROM (
    SELECT id,
      subsystem,
      SUM(drain_w * dur / 1e9) AS joules
    FROM real_rail_power
      JOIN power_counters
    WHERE real_rail_power.name = power_counters.name
    GROUP BY id,
      subsystem
  ) p
  JOIN combined_overall_rail_slices s
WHERE s.id = p.id
ORDER BY s.id;
