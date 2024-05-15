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

-- Device specific mapping from CPU to policy
CREATE PERFETTO TABLE _cpu_to_policy_map
AS
WITH data(device, cpu, policy) AS (
  VALUES
  ("eos", 0, 0),
  ("eos", 1, 0),
  ("eos", 2, 0),
  ("eos", 3, 0),
  ("raven", 0, 0),
  ("raven", 1, 0),
  ("raven", 2, 0),
  ("raven", 3, 0),
  ("raven", 4, 4),
  ("raven", 5, 4),
  ("raven", 6, 6),
  ("raven", 7, 6)
)
select * from data;

-- Prefilter vote_tbl based on device
CREATE TABLE _device_specific_map
AS
SELECT
  cpu, policy
FROM _cpu_to_policy_map as cp_map, android_device_name as device
WHERE cp_map.device = device.name;

CREATE INDEX cpu_policy ON _device_specific_map(cpu, policy);

-- Convert CPU to policy based on device
CREATE PERFETTO FUNCTION _convert_cpu_to_policy(cpu INT)
RETURNS INT AS
SELECT
  device_map.policy
FROM _device_specific_map as device_map
WHERE device_map.cpu = $cpu;

-- Policy and freq that will give minimum volt vote
CREATE PERFETTO TABLE _device_min_volt_vote
AS
WITH data(device, policy, freq) AS (
  VALUES
  ("eos", 0, 614400),
  ("raven", 4, 400000)
)
select * from data;

-- Get policy corresponding to minimum volt vote
CREATE PERFETTO FUNCTION _get_min_policy_vote()
RETURNS INT AS
SELECT
  vote_tbl.policy
FROM _device_min_volt_vote as vote_tbl, android_device_name as device
WHERE vote_tbl.device = device.name;

-- Get frequency corresponding to minimum volt vote
CREATE PERFETTO FUNCTION _get_min_freq_vote()
RETURNS INT AS
SELECT
 vote_tbl.freq
FROM _device_min_volt_vote as vote_tbl, android_device_name as device
WHERE vote_tbl.device = device.name;
