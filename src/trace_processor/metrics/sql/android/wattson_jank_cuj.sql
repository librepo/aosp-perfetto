--
-- Copyright 2024 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the "License");
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an "AS IS" BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.

INCLUDE PERFETTO MODULE wattson.curves.grouped;

DROP VIEW IF EXISTS _app_startup_window;
CREATE PERFETTO VIEW _app_startup_window AS
SELECT
  ts,
  dur
FROM slice
WHERE name GLOB '*<LAUNCHER_OPEN_ALL_APPS::swipe>*'
ORDER by dur DESC
LIMIT 1;

DROP TABLE IF EXISTS _windowed_wattson;
CREATE VIRTUAL TABLE _windowed_wattson
USING
  SPAN_JOIN(_app_startup_window, wattson_estimate_per_component);

DROP VIEW IF EXISTS _wattson_components_filtered;
CREATE PERFETTO VIEW _wattson_components_filtered AS
WITH _individual_totals AS (
  SELECT
    -- LUT for l3 is scaled by 10^6 to save resolution, so do the inversion
    -- scaling by 10^6 after the summation to minimize losing resolution
    SUM(l3) / 1000000 as total_l3,
    -- Scale by 10^9 to convert dur ns to s
    SUM(dur * little_cpus) / 1000000000 as total_little_cpus,
    SUM(dur * mid_cpus) / 1000000000 as total_mid_cpus,
    SUM(dur * big_cpus) / 1000000000 as total_big_cpus
  FROM _windowed_wattson
  ),
  _windowed_wattson_totals AS (
    SELECT
      ROUND(total_l3, 2) as total_l3,
      ROUND(total_little_cpus, 2) as total_little_cpus,
      ROUND(total_mid_cpus, 2) as total_mid_cpus,
      ROUND(total_big_cpus, 2) as total_big_cpus,
      ROUND(total_l3 + total_little_cpus + total_mid_cpus + total_big_cpus, 2) as total
    FROM _individual_totals
  )
SELECT
  'l3' as name,
  total_l3 as estimate
FROM _windowed_wattson_totals
UNION ALL
SELECT
  'little_cpus' as name,
  total_little_cpus as estimate
FROM _windowed_wattson_totals
UNION ALL
SELECT
  'mid_cpus' as name,
  total_mid_cpus as estimate
FROM _windowed_wattson_totals
UNION ALL
SELECT
  'big_cpus' as name,
  total_big_cpus as estimate
FROM _windowed_wattson_totals
UNION ALL
SELECT
  'total' as name,
  total as estimate
FROM _windowed_wattson_totals;

DROP VIEW IF EXISTS wattson_jank_cuj_output;
CREATE PERFETTO VIEW wattson_jank_cuj_output AS
SELECT AndroidWattsonJankCujMetric(
  'component_info', (
    SELECT RepeatedField(
      AndroidWattsonComponentEstimate(
        'name', name,
        'estimate', estimate
      )
    )
    FROM _wattson_components_filtered
  )
)
