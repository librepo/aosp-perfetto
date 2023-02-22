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

DROP VIEW IF EXISTS internal_adservices_view;

CREATE VIEW internal_adservices_view
AS
SELECT
  ts AS start_time,
  ts + dur AS end_time,
  dur AS latency
FROM slice
WHERE slice.name GLOB 'RunOnDeviceAdSelection';

DROP VIEW IF EXISTS adservices_output;

CREATE VIEW adservices_output
AS
SELECT
  AndroidAdServicesMetric(
    'on_device_ad_selection',
    (
      SELECT
        RepeatedField(
          AndroidAdservicesMetric_FLEDGEAdSelection(
            'start_time', start_time, 'end_time', end_time, 'latency', latency))
      FROM internal_adservices_view
    ));
