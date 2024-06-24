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
--

-- For a given counter timeline (e.g. a single counter track), returns
-- intervals of time and the amount by which the counter has changed between the
-- current sample and the next one.
--
-- For example given the following data for a counter track:
-- ts=0, value=10
-- ts=10, value=10
-- ts=20, value=30
-- ts=40, value=40
--
-- Will return the following intervals
-- ts=0, dur=10, delta=0
-- ts=10, dur=10, delta=20
-- ts=20, dur=20, delta=10
CREATE PERFETTO VIEW counter_delta(
  -- Start timestamp
  ts INT,
  -- Interval duration
  dur INT,
  -- Track id
  track_id INT,
  -- Delta of the counter value between ts and ts + dur
  delta DOUBLE)
AS
WITH
  delta AS (
    SELECT
      ts,
      LEAD(ts) OVER (PARTITION BY track_id ORDER BY ts ASC) AS next_ts,
      value,
      LEAD(value) OVER (PARTITION BY track_id ORDER BY ts ASC) AS next_value,
      track_id
    FROM
      counter
  )
SELECT
  ts,
  next_ts - ts AS dur,
  next_value - value AS delta,
  track_id
FROM
  delta
WHERE
  next_ts IS NOT NULL;
