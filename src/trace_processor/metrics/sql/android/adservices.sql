--
-- Copyright 2023 The Android Open Source Project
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

CREATE VIEW on_device_ad_selection
AS
SELECT
  (SELECT ts FROM slices WHERE name = 'RunOnDeviceAdSelection') AS start_time,
  (SELECT ts + dur FROM slices WHERE name = 'RunOnDeviceAdSelection') AS end_time;

CREATE VIEW latency_time
AS SELECT start_time, end_time, ((end_time - start_time) / 1e6) AS latency FROM range_time;

CREATE VIEW loadsdk_output
AS
SELECT
  LoadSdk(
    'on_device_ad_selection',
    (
      SELECT
        RepeatedField(
          AndroidAdservicesMetric_FLEDGEAdSelection(
            'start_time', start_time, 'end_time', end_time, 'latency', latency))
      FROM latency_time
    ));
