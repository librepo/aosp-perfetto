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

SELECT IMPORT('common.timestamps');

-- View of raw battery stats counters.
--
-- @column ts                  Timestamp in nanoseconds.
-- @column value               The value of the counter.
-- @column name                The name of the counter track.
-- @column dur                 The duration until the next value on the track.
CREATE VIEW android_battery_stats_counter AS
SELECT
  ts,
  counter.value,
  counter_track.name,
  LEAD(ts, 1, TRACE_END()) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur
FROM counter
JOIN counter_track
  ON counter.track_id = counter_track.id
WHERE counter_track.name LIKE 'battery_stats.%';


-- View of human readable battery stats counter-based states. These are recorded
-- by BatteryStats as a bitmap where each 'category' has a unique value at any
-- given time.
--
-- @column ts                  Timestamp in nanoseconds.
-- @column dur                 The duration the state was active.
-- @column name                The name of the counter track.
-- @column value               The counter value as a human readable string.
CREATE VIEW android_battery_stats_state AS
SELECT
  ts,
  dur,
  name,
  CASE
    WHEN (name = 'battery_stats.wifi_scan' OR
          name = 'battery_stats.wifi_radio' OR
          name = 'battery_stats.mobile_radio' OR
          name = 'battery_stats.audio' OR
          name = 'battery_stats.video' OR
          name = 'battery_stats.camera' OR
          name = 'battery_stats.power_save' OR
          name = 'battery_stats.phone_in_call')
      THEN
        CASE value
          WHEN 0 THEN 'inactive'
          WHEN 1 THEN 'active'
          ELSE 'unknown'
          END
    WHEN name = 'battery_stats.wifi'
      THEN
        CASE value
          WHEN 0 THEN 'off'
          WHEN 1 THEN 'on'
          ELSE 'unknown'
          END
    WHEN name = 'battery_stats.phone_state'
      THEN
        CASE value
          WHEN 0 THEN 'in'
          WHEN 1 THEN 'out'
          WHEN 2 THEN 'emergency'
          WHEN 3 THEN 'off'
          ELSE 'unknown'
          END
    WHEN (name = 'battery_stats.phone_signal_strength' OR
          name = 'battery_stats.wifi_signal_strength')
      THEN
        CASE value
          WHEN 0 THEN 'none'
          WHEN 1 THEN 'poor'
          WHEN 2 THEN 'moderate'
          WHEN 3 THEN 'good'
          WHEN 4 THEN 'great'
          ELSE 'unknown'
          END
    WHEN name = 'battery_stats.wifi_suppl'
      THEN
        CASE value
          WHEN 0 THEN 'invalid'
          WHEN 1 THEN 'disconn'
          WHEN 2 THEN 'disabled'
          WHEN 3 THEN 'inactive'
          WHEN 4 THEN 'scanning'
          WHEN 5 THEN 'authenticating'
          WHEN 6 THEN 'associating'
          WHEN 7 THEN 'associated'
          WHEN 8 THEN '4-way-handshake'
          WHEN 9 THEN 'group-handshake'
          WHEN 10 THEN 'completed'
          WHEN 11 THEN 'dormant'
          WHEN 12 THEN 'uninit'
          ELSE 'unknown'
          END
    WHEN name = 'battery_stats.data_conn'
      THEN
        CASE value
          WHEN 0 THEN 'oos'
          WHEN 1 THEN 'gprs'
          WHEN 2 THEN 'edge'
          WHEN 3 THEN 'umts'
          WHEN 4 THEN 'cdma'
          WHEN 5 THEN 'evdo_0'
          WHEN 6 THEN 'evdo_A'
          WHEN 7 THEN '1xrtt'
          WHEN 8 THEN 'hsdpa'
          WHEN 9 THEN 'hsupa'
          WHEN 10 THEN 'hspa'
          WHEN 11 THEN 'iden'
          WHEN 12 THEN 'evdo_b'
          WHEN 13 THEN 'lte'
          WHEN 14 THEN 'ehrpd'
          WHEN 15 THEN 'hspap'
          WHEN 16 THEN 'gsm'
          WHEN 17 THEN 'td_scdma'
          WHEN 18 THEN 'iwlan'
          WHEN 19 THEN 'lte_ca'
          WHEN 20 THEN 'nr'
          WHEN 21 THEN 'emngcy'
          WHEN 22 THEN 'other'
          ELSE 'unknown'
          END
    ELSE CAST(value AS text)
    END AS value
FROM android_battery_stats_counter;


-- View of event based implicit spans. The second type of battery_stats event
-- are recorded as instants. Some of these indicate start and end periods with
-- a '+' or '-' prefix respectively. This view extracts the implicit spans from
-- the start and stop events. While this is generally safe, the key used for
-- events isn't guaranteed to be unique.
--
-- Example event slice.name:
--   -top=10215:"com.google.android.apps.nexuslauncher"
--
-- @column track_name          The battery stats track name.
-- @column ts                  Timestamp in nanoseconds.
-- @column dur                 The duration of the event.
-- @column str_value           The string part of the event identifier.
-- @column int_value           The integer part of the event identifier.
CREATE VIEW android_battery_stats_spans AS
WITH
  Instants AS (
    SELECT
      ts,
      track.name AS track_name,
      str_split(slice.name, '=', 1) AS key,
      substr(slice.name, 1, 1) = '+' AS start
    FROM slice
    JOIN track
      ON slice.track_id = track.id
    WHERE
      track_name LIKE 'battery_stats.%'
      AND substr(slice.name, 1, 1) IN ('+', '-')
  ),
  Windows AS (
    SELECT
      *,
      LAG(ts) OVER (PARTITION BY track_name, key ORDER BY ts) AS last_ts,
      LEAD(ts) OVER (PARTITION BY track_name, key ORDER BY ts) AS next_ts
    FROM Instants
  ),
  Spans AS (
    -- This gets most events using their start instant.
    SELECT track_name, ts, IFNULL(next_ts, TRACE_END()) - ts AS dur, key
    FROM Windows
    WHERE start
    UNION ALL
    -- For events that started before the trace, use the end instant.
    SELECT track_name, TRACE_START() AS ts, ts - TRACE_START() AS dur, key
    FROM Windows
    WHERE last_ts IS NULL AND NOT start
  )
SELECT
  ts,
  dur,
  track_name,
  str_split(key, '"', 1) AS str_value,
  CAST(str_split(key, ':', 0) AS INT64) AS int_value
FROM Spans;
