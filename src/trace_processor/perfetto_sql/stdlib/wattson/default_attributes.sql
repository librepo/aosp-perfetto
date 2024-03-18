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

-- Default table of various attributes that can be modified depending on the run or device.
CREATE TABLE IF NOT EXISTS wattson_run_specific_attributes
AS
SELECT
  0 AS CPU0_deep_idle_offset_ns,
  0 AS CPU1_deep_idle_offset_ns,
  0 AS CPU2_deep_idle_offset_ns,
  0 AS CPU3_deep_idle_offset_ns,
  0 AS CPU4_deep_idle_offset_ns,
  0 AS CPU5_deep_idle_offset_ns,
  0 AS CPU6_deep_idle_offset_ns,
  0 AS CPU7_deep_idle_offset_ns,
  0 as start_time_ns,
  9223372036854775808 as dur_ns;

