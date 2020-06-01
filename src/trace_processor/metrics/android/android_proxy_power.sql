--
-- Copyright 2020 The Android Open Source Project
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
--

SELECT RUN_METRIC('android/android_cpu_agg.sql');

SELECT RUN_METRIC('android/power_profiles.sql');

CREATE VIEW power_view AS
SELECT
  cpu_freq_view.cpu AS cpu,
  ts,
  dur,
  power AS power_ma
FROM cpu_freq_view
JOIN power_profiles ON (
  power_profiles.device = 'sunfish'
  AND power_profiles.cpu = cpu_freq_view.cpu
  AND power_profiles.freq = cpu_freq_view.freq_khz
);

-- View that joins the cpufreq table with the slice table.
CREATE VIRTUAL TABLE power_per_thread
USING SPAN_LEFT_JOIN(sched PARTITIONED cpu, power_view PARTITIONED cpu);
