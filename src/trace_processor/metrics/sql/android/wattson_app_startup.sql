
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

INCLUDE PERFETTO MODULE android.startup.startups;
INCLUDE PERFETTO MODULE wattson.curves.grouped;

DROP VIEW IF EXISTS _app_startup_window;
CREATE PERFETTO VIEW _app_startup_window AS
SELECT
  ts,
  dur
FROM android_startups;

DROP TABLE IF EXISTS _windowed_wattson;
CREATE VIRTUAL TABLE _windowed_wattson
USING
  SPAN_JOIN(_app_startup_window, wattson_estimate_per_component);

DROP VIEW IF EXISTS _wattson_components_filtered;
CREATE PERFETTO VIEW _wattson_components_filtered AS
WITH _individual_totals AS (
  SELECT
    SUM(l3) as total_l3,
    -- Scale by 10^9 to convert dur ns to s
    SUM(dur * little_cpus) total_little_cpus,
    SUM(dur * mid_cpus) total_mid_cpus,
    SUM(dur * big_cpus) total_big_cpus
  FROM _windowed_wattson
  ),
  _windowed_wattson_totals AS (
    SELECT
      ROUND(total_l3, 2) as total_l3,
      ROUND(total_little_cpus, 2) as total_little_cpus,
      ROUND(total_mid_cpus, 2) as total_mid_cpus,
      ROUND(total_big_cpus, 2) as total_big_cpus
    FROM _individual_totals
  )
SELECT
  -- scale by 1000 since LUT is scaled by 10^6 and dividing by ns
  'l3' as name,
  total_l3 * 1000 / SUM(dur) as estimate_mw
FROM _windowed_wattson_totals, _app_startup_window
UNION ALL
SELECT
  'little_cpus' as name,
  total_little_cpus / SUM(dur) as estimate_mw
FROM _windowed_wattson_totals, _app_startup_window
UNION ALL
SELECT
  'mid_cpus' as name,
  total_mid_cpus / SUM(dur) as estimate_mw
FROM _windowed_wattson_totals, _app_startup_window
UNION ALL
SELECT
  'big_cpus' as name,
  total_big_cpus / SUM(dur) as estimate_mw
FROM _windowed_wattson_totals, _app_startup_window;

DROP VIEW IF EXISTS wattson_app_startup_output;
CREATE PERFETTO VIEW wattson_app_startup_output AS
SELECT AndroidWattsonAppStartupMetric(
  'num_app_startups', (SELECT COUNT(dur) FROM _app_startup_window),
  'total_app_startups_dur', (SELECT SUM(dur) FROM _app_startup_window),
  'component_info', (
    SELECT RepeatedField(
      AndroidWattsonComponentEstimate(
        'name', name,
        'estimate_mw', estimate_mw
      )
    )
    FROM _wattson_components_filtered
  )
)
