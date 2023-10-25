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

CREATE PERFETTO MACRO overlapping_transition(x TableOrSubquery)
  RETURNS TableOrSubquery AS
(WITH spans AS (
SELECT ts AS start_ts, ts + dur AS end_ts, key FROM idle_period
  ),
  starts AS (
    SELECT start_ts AS ts, key, 1 AS count FROM spans
  ),
  ends AS (
    SELECT end_ts AS ts, key, -1 AS count FROM spans
  ),
  events AS (
    SELECT * FROM starts
    UNION ALL
    SELECT * FROM ends
  ),
  agg AS MATERIALIZED(
    SELECT ts, key, sum(count) OVER (PARTITION BY key ORDER BY ts) AS count FROM events
  ), adj AS (
    SELECT
      ts, count, key, lag(count) OVER (PARTITION BY key ORDER BY ts) AS prev_count
    FROM agg
  ),
  bucket AS (
    SELECT ts, count, key, 'start' AS type FROM adj WHERE count > prev_count
    UNION ALL
    SELECT ts, count, key, 'end' AS type FROM adj WHERE count < prev_count
  ),
  INTERVAL AS (
    SELECT ts, count, key, lead(ts) OVER (PARTITION BY key ORDER BY ts) AS end_ts, type FROM bucket
  )
SELECT ts, end_ts - ts AS dur, count, key
FROM INTERVAL
WHERE dur > 0 and count > 0);

CREATE PERFETTO MACRO overlapping_spans(x TableOrSubquery)
  RETURNS TableOrSubquery AS
(WITH spans AS (
SELECT ts AS start_ts, ts + dur AS end_ts, key FROM $x
  ),
  starts AS (
    SELECT start_ts AS ts, key, 1 AS count FROM spans
  ),
  ends AS (
    SELECT end_ts AS ts, key, -1 AS count FROM spans
  ),
  events AS (
    SELECT * FROM starts
    UNION ALL
    SELECT * FROM ends
  ),
  agg AS MATERIALIZED(
    SELECT ts, key, sum(count) OVER (PARTITION BY key ORDER BY ts) AS count FROM events
  ),
  adj AS (
    SELECT
      ts, count, key, lag(count) OVER (PARTITION BY key ORDER BY ts) AS prev_count, lag(ts) OVER (ORDER BY ts) AS prev_ts
    FROM agg
  ),
  bucket AS (
    SELECT ts, key, 'start' AS type FROM adj WHERE count > 0 AND prev_count = 0 OR prev_count IS NULL
    UNION ALL
    SELECT ts, key, 'end' AS type FROM adj WHERE count = 0 AND prev_count > 0
  ),
  bucket_dur AS (
    SELECT ts, key, lead(ts) OVER (PARTITION BY key ORDER BY ts) AS end_ts, type FROM bucket
  ),
  INTERVAL AS (
    SELECT ts, end_ts - ts AS dur, key
    FROM bucket_dur
    WHERE type = 'start' AND dur > 0
  ),
  start_buckets AS (
    SELECT interval.ts, interval.dur, agg.key, rank() OVER (PARTITION BY agg.key ORDER BY interval.ts) AS start_rank
    FROM INTERVAL
    LEFT JOIN agg
      ON agg.key = interval.key AND agg.ts = interval.ts
    GROUP BY interval.ts
  ),
  partitions AS (
    SELECT agg.*, start_buckets.start_rank AS start_rank, agg.key
    FROM agg
    LEFT JOIN start_buckets
      ON agg.key = start_buckets.key AND start_buckets.ts = agg.ts
  ),
  filled_partitions AS (
    SELECT ts, count, key, max(start_rank) OVER (PARTITION BY key ORDER BY ts) AS start_rank FROM partitions
  ),
  max_buckets AS (
    SELECT start_rank, key, max(count) AS count FROM filled_partitions GROUP BY start_rank
  )
SELECT start_buckets.ts, start_buckets.dur, max_buckets.count, start_buckets.key
FROM start_buckets
JOIN max_buckets ON start_buckets.key AND max_buckets.key AND start_buckets.start_rank = max_buckets.start_rank);
