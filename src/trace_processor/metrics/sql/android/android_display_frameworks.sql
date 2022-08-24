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

CREATE VIEW update_power_state_per_frame AS
SELECT
  avg(dur) as update_power_state_latency_avg
FROM slice
WHERE slice.name='DisplayPowerController#updatePowerState' AND slice.dur >= 0;

CREATE VIEW android_display_frameworks_output
AS
SELECT
  AndroidDisplayFrameworks(
    'update_power_state',
    (
      SELECT
        RepeatedField(
          AndroidDisplayFrameworks_UpdatePowerState(
            'latency', update_power_state_latency_avg))
      FROM update_power_state_per_frame
    ));
