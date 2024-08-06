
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

DROP VIEW IF EXISTS _wattson_period_windows;
CREATE PERFETTO VIEW _wattson_period_windows AS
SELECT
  (SELECT ts FROM slice WHERE name == "wattson_start") as ts,
  (SELECT ts FROM slice WHERE name == "wattson_stop")
  - (SELECT ts FROM slice WHERE name == "wattson_start") as dur,
  0 as period_id;

SELECT RUN_METRIC(
  'android/wattson_rail_relations.sql',
  'window_table',
  '_wattson_period_windows'
);

DROP VIEW IF EXISTS wattson_markers_estimate_output;
CREATE PERFETTO VIEW wattson_markers_estimate_output AS
SELECT AndroidWattsonTimePeriodMetric(
  'metric_version', 1,
  'period_type', 'markers',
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
