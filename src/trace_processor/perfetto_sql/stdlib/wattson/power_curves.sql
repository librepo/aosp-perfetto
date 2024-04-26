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

-- Device specific power curves with 1D dependency (i.e. power characteristics
-- are dependent only on one CPU policy)
CREATE PERFETTO TABLE _power_curves_1d
AS
WITH data(device, policy, frequency, idle, power) AS (
  VALUES
  -- 255 represents static power; needs to be same type as rest
  ("eos", 0, 614400, -1, 9.41),
  ("eos", 0, 614400, 0, 0.76),
  ("eos", 0, 614400, 1, 0),
  ("eos", 0, 614400, 255, 4.8),
  ("eos", 0, 864000, -1, 13.64),
  ("eos", 0, 864000, 0, 0.83),
  ("eos", 0, 864000, 1, 0),
  ("eos", 0, 864000, 255, 6.68),
  ("eos", 0, 1363200, -1, 24.83),
  ("eos", 0, 1363200, 0, 1.1),
  ("eos", 0, 1363200, 1, 0),
  ("eos", 0, 1363200, 255, 12.6),
  ("eos", 0, 1708800, -1, 39.69),
  ("eos", 0, 1708800, 0, 1.34),
  ("eos", 0, 1708800, 1, 0),
  ("eos", 0, 1708800, 255, 18.39)
)
select * from data;

-- Gets power corresponding to a CPU's state
CREATE PERFETTO FUNCTION _get_power(cpu INT, freq INT, idle INT)
RETURNS INT AS
SELECT
  pc.power
FROM _power_curves_1d as pc, android_device_name as device
WHERE
  pc.device = device.name AND
  pc.policy = _convert_cpu_to_policy($cpu) AND
  pc.frequency = $freq AND
  pc.idle = $idle;

