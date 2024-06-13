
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
  dur,
  ROW_NUMBER() OVER (ORDER BY ts) as startup_id
FROM android_startups;

DROP TABLE IF EXISTS _windowed_wattson;
CREATE VIRTUAL TABLE _windowed_wattson
USING
  SPAN_JOIN(_app_startup_window, wattson_estimate_per_component);

DROP VIEW IF EXISTS _wattson_components_filtered;
CREATE PERFETTO VIEW _wattson_components_filtered AS
WITH _energy_in_windows AS (
  SELECT
    SUM(l3) as total_l3,
    SUM(dur * little_cpus) total_little_cpus,
    SUM(dur * mid_cpus) total_mid_cpus,
    SUM(dur * big_cpus) total_big_cpus,
    SUM(dur) as total_dur,
    startup_id
  FROM _windowed_wattson
  GROUP BY startup_id
  ),
  _average_power_in_windows AS (
    SELECT
      -- L3/SCU interconnect is already scaled by 10^6 in the L3 LUTs, so when
      -- converting to mW by dividing by ns, need to scale by 10^3
      ROUND(total_l3 * 1000 / total_dur, 2) as estimate_scu_interconnect_mw,
      ROUND(total_little_cpus / total_dur, 2) as estimate_little_cpus_mw,
      ROUND(total_mid_cpus / total_dur, 2) as estimate_mid_cpus_mw,
      ROUND(total_big_cpus / total_dur, 2) as estimate_big_cpus_mw,
      total_dur,
      startup_id
    FROM _energy_in_windows
    GROUP BY startup_id
  )
SELECT * from _average_power_in_windows;

DROP VIEW IF EXISTS wattson_app_startup_output;
CREATE PERFETTO VIEW wattson_app_startup_output AS
SELECT AndroidWattsonAppStartupMetric(
  'startups_info', (
    SELECT RepeatedField(
      AndroidWattsonComponentEstimate(
        'startup_id', startup_id,
        'estimate_scu_interconnect_mw', estimate_scu_interconnect_mw,
        'estimate_little_cpus_mw', estimate_little_cpus_mw,
        'estimate_mid_cpus_mw', estimate_mid_cpus_mw,
        'estimate_big_cpus_mw', estimate_big_cpus_mw
      )
    )
    FROM _wattson_components_filtered
  ),
  'num_startups', (SELECT COUNT(dur) FROM _app_startup_window),
  'avg_startup_dur', (SELECT cast_int!(AVG(dur)) FROM _app_startup_window),
  'avg_startup_info', AndroidWattsonComponentEstimate(
    'startup_id', -1,
    'estimate_scu_interconnect_mw',
    (SELECT AVG(estimate_scu_interconnect_mw) as estimate_scu_interconnect_mw
      FROM _wattson_components_filtered),
    'estimate_little_cpus_mw',
    (SELECT AVG(estimate_little_cpus_mw) as estimate_little_cpus_mw
      FROM _wattson_components_filtered),
    'estimate_mid_cpus_mw',
    (SELECT AVG(estimate_mid_cpus_mw) as estimate_mid_cpus_mw
      FROM _wattson_components_filtered),
    'estimate_big_cpus_mw',
    (SELECT AVG(estimate_big_cpus_mw) as estimate_big_cpus_mw
      FROM _wattson_components_filtered)
  )
);

