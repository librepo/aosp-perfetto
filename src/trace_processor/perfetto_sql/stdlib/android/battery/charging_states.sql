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
INCLUDE PERFETTO MODULE counters.intervals;

-- All device charging states (with timestamp and duration)
-- mapped to a human readable string.
CREATE PERFETTO TABLE android_charging_states(
  -- Internal identifier of counter id.
  id INT,
  -- Timestamp at which the device charging state began.
  ts INT,
  -- Duration of the device charging state.
  dur INT,
  -- Device charging state: Charging, Discharging, Not charging
  -- (when the charger is present but battery is not charging),
  -- Full, Unknown
  charging_state STRING
) AS
  SELECT
    ROW_NUMBER() OVER () AS id,
    ts,
    dur,
    charging_state
  FROM (
    WITH
      _counter AS (
        SELECT counter.id, ts, 0 AS track_id, value
        FROM counter
        JOIN counter_track
          ON counter_track.id = counter.track_id
        WHERE counter_track.name = 'BatteryStatus'
      )
    SELECT
      ts,
      dur,
      CASE
        value
        -- 0 and 1 are both 'Unknown'
        WHEN 2 THEN 'Charging'
        WHEN 3 THEN 'Discharging'
        -- special case when charger is present but battery isn't charging
        WHEN 4 THEN 'Not charging'
        WHEN 5 THEN 'Full'
        ELSE 'Unknown'
        END AS charging_state
    FROM counter_leading_intervals !(_counter)
    WHERE dur > 0
    UNION
    SELECT TRACE_START(), TRACE_DUR(), 'Unknown'
    WHERE NOT EXISTS (
      SELECT * FROM _counter
    ) AND TRACE_DUR() > 0
  );
