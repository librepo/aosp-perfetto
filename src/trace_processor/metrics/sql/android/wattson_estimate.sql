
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

INCLUDE PERFETTO MODULE wattson.curves.ungrouped;
INCLUDE PERFETTO MODULE wattson.metrics_helper;

DROP VIEW IF EXISTS _wattson_period_windows;
CREATE PERFETTO VIEW _wattson_period_windows AS
WITH
first_ts AS (
  SELECT MIN(ts) as first_ts
  FROM _system_state_curves
),
last_ts AS (
  SELECT MAX(ts) as last_ts
  FROM _system_state_curves
)
SELECT
  ft.first_ts as ts,
  lt.last_ts - ft.first_ts as dur,
  0 as period_id
FROM first_ts as ft, last_ts as lt;

DROP TABLE IF EXISTS _windowed_wattson;
CREATE VIRTUAL TABLE _windowed_wattson
USING
  SPAN_JOIN(_wattson_period_windows, _system_state_curves);

DROP VIEW IF EXISTS _wattson_base_components_pws;
CREATE PERFETTO VIEW _wattson_base_components_pws AS
SELECT * FROM _wattson_base_components_pws!(_windowed_wattson);

DROP VIEW IF EXISTS _wattson_cpu_rail_total;
CREATE PERFETTO VIEW _wattson_cpu_rail_total AS
SELECT * FROM _wattson_cpu_rail_total!(_wattson_base_components_pws);

DROP VIEW IF EXISTS _wattson_cpu_subsubrail_grouped;
CREATE PERFETTO VIEW _wattson_cpu_subsubrail_grouped AS
SELECT * FROM _wattson_cpu_subsubrail_grouped!(_wattson_base_components_pws);

DROP VIEW IF EXISTS _wattson_cpu_subrail_grouped;
CREATE PERFETTO VIEW _wattson_cpu_subrail_grouped AS
SELECT * FROM _wattson_cpu_subrail_grouped!(
  _wattson_base_components_pws,
  _wattson_cpu_subsubrail_grouped
);

-- Grouped by CPUs, the smallest building block available
DROP VIEW IF EXISTS _cpu_subsubrail_estimate_per_startup_proto;
CREATE PERFETTO VIEW _cpu_subsubrail_estimate_per_startup_proto AS
SELECT
  period_id,
  policy,
  RepeatedField(
    AndroidWattsonRailEstimate(
      'name', name,
      'estimate_mw', estimate_mw
    )
  ) AS proto
FROM _wattson_cpu_subsubrail_grouped
GROUP BY period_id, policy;

-- Grouped by CPU policy
DROP VIEW IF EXISTS _cpu_subrail_estimate_per_startup_proto;
CREATE PERFETTO VIEW _cpu_subrail_estimate_per_startup_proto AS
SELECT
  period_id,
  RepeatedField(
    AndroidWattsonRailEstimate(
      'name', name,
      'estimate_mw', estimate_mw,
      'rail', _cpu_subsubrail_estimate_per_startup_proto.proto
    )
  ) AS proto
FROM _wattson_cpu_subrail_grouped
-- Some subrails will not have any subsubrails, so LEFT JOIN
LEFT JOIN _cpu_subsubrail_estimate_per_startup_proto USING (period_id, policy)
GROUP BY period_id;

-- Grouped into single entry for entirety of CPU system
DROP VIEW IF EXISTS _cpu_rail_estimate_per_startup_proto;
CREATE PERFETTO VIEW _cpu_rail_estimate_per_startup_proto AS
SELECT
  period_id,
  RepeatedField(
    AndroidWattsonRailEstimate(
      'name', name,
      'estimate_mw', estimate_mw,
      'rail', _cpu_subrail_estimate_per_startup_proto.proto
    )
  ) AS proto
FROM _wattson_cpu_rail_total
JOIN _cpu_subrail_estimate_per_startup_proto USING (period_id)
GROUP BY period_id;

DROP VIEW IF EXISTS wattson_estimate_output;
CREATE PERFETTO VIEW wattson_estimate_output AS
SELECT AndroidWattsonTimePeriodMetric(
  'metric_version', 1,
  'period_type', 'full_trace',
  'period_info', (
    SELECT RepeatedField(
      AndroidWattsonEstimateInfo(
        'period_dur', dur,
        'rail', _cpu_rail_estimate_per_startup_proto.proto
      )
    )
    FROM _wattson_period_windows
    JOIN _cpu_rail_estimate_per_startup_proto USING (period_id)
  )
);
