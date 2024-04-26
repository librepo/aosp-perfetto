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

INCLUDE PERFETTO MODULE android.device;
INCLUDE PERFETTO MODULE wattson.cpu_to_policy;
INCLUDE PERFETTO MODULE wattson.device_curves;

-- Create smaller 1d table that is filtered for device.
CREATE TABLE _curves_1d
AS
SELECT
  policy, freq_khz, static, active, idle0, idle1
FROM _device_curves_1d as dc, android_device_name as device
WHERE dc.device = device.name;

CREATE INDEX policy_freq ON _curves_1d(policy, freq_khz);

-- Gets curve corresponding to a CPU's state
CREATE PERFETTO FUNCTION _get_curve_1d(cpu INT, freq_khz INT, idle INT)
RETURNS INT AS
SELECT
  CASE
    WHEN $idle = -1  THEN curves.active
    WHEN $idle = 0   THEN curves.idle0
    WHEN $idle = 1   THEN curves.idle1
    ELSE NULL
  END
FROM _curves_1d as curves
WHERE
  curves.policy = _convert_cpu_to_policy($cpu) AND
  curves.freq_khz = $freq_khz;

-- Create smaller 2d table that is filtered for device.
CREATE TABLE _curves_2d
AS
SELECT
  freq_khz, other_policy, other_freq_khz, static, active, idle0, idle1
FROM _device_curves_2d as dc, android_device_name as device
WHERE dc.device = device.name;

CREATE INDEX freq_other_freq_other_policy ON _curves_2d(other_policy, other_freq_khz, freq_khz);

-- Gets curve corresponding to a CPU's state dependent on other CPUs.
CREATE PERFETTO FUNCTION
_get_curve_2d(freq_khz INT, other_cpu INT, other_freq_khz INT, idle INT)
RETURNS INT AS
SELECT
  CASE
    WHEN $idle = -1  THEN curves.active
    WHEN $idle = 0   THEN curves.idle0
    WHEN $idle = 1   THEN curves.idle1
    ELSE NULL
  END
FROM _curves_2d as curves
WHERE
  curves.freq_khz = $freq_khz AND
  curves.other_policy = _convert_cpu_to_policy($other_cpu) AND
  curves.other_freq_khz = $other_freq_khz;

-- Create smaller 1d table that is filtered for device.
CREATE TABLE _curves_l3
AS
SELECT
  freq_khz, other_policy, other_freq_khz, l3_hit, l3_miss
FROM _device_curves_l3 as dc, android_device_name as device
WHERE dc.device = device.name;

CREATE INDEX policy_freq_other_policy_l3 ON _curves_l3(other_policy, freq_khz, other_freq_khz);

-- Gets L3 curve depending on system state.
CREATE PERFETTO FUNCTION
_get_curve_l3(freq_khz INT, other_cpu INT, other_freq_khz INT, is_l3_hit BOOL)
RETURNS INT AS
SELECT
  CASE
    WHEN $is_l3_hit = TRUE  THEN curves.l3_hit
    WHEN $is_l3_hit = FALSE THEN curves.l3_miss
    ELSE NULL
  END AS static_curve
FROM _curves_l3 as curves
WHERE
  curves.freq_khz = $freq_khz AND
  curves.other_policy = _convert_cpu_to_policy($other_cpu) AND
  curves.other_freq_khz = $other_freq_khz;

-- Gets curve corresponding to a CPU's state
CREATE PERFETTO FUNCTION _get_static_1d(freq_khz INT)
RETURNS INT AS
SELECT curves.static
FROM _curves_1d as curves
WHERE
  curves.policy = 0 AND
  curves.freq_khz = $freq_khz;

-- Gets curve corresponding to a CPU's state dependent on other CPUs.
CREATE PERFETTO FUNCTION _get_static_2d(freq_khz INT, other_cpu INT, other_freq_khz INT)
RETURNS INT AS
SELECT curves.static
FROM _curves_2d as curves
WHERE
  curves.freq_khz = $freq_khz AND
  curves.other_policy = _convert_cpu_to_policy($other_cpu) AND
  curves.other_freq_khz = $other_freq_khz;

-- Gets L3 curve depending on system state.
CREATE PERFETTO FUNCTION
_get_static_curve(freq_khz INT, other_cpu INT, other_freq_khz INT)
RETURNS INT AS
SELECT
  IFNULL(
    _get_static_1d($freq_khz),
    _get_static_2d($freq_khz, $other_cpu, $other_freq_khz)
  );

