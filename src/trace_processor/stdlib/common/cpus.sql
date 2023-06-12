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


CREATE TABLE internal_cpu_sizes AS
SELECT 0 AS n, 'little' AS size
UNION
SELECT 1 AS n, 'mid' AS size
UNION
SELECT 2 AS n, 'big' AS size;

CREATE TABLE internal_ranked_cpus AS
SELECT
 (DENSE_RANK() OVER win) - 1 AS n,
 cpu
FROM (
  SELECT
    track.cpu AS cpu,
    MAX(counter.value) AS maxfreq
  FROM counter
  JOIN cpu_counter_track AS track
  ON (counter.track_id = track.id)
  WHERE track.name = "cpufreq"
  GROUP BY track.cpu
)
WINDOW win AS (ORDER BY maxfreq);

-- Guess size of CPU.
-- On some multicore devices the cores are heterogeneous and divided
-- into two or more 'sizes'. In a typical case a device might have 8
-- cores of which 4 are 'little' (low power & low performance) and 4
-- are 'big' (high power & high performance). This functions attempts
-- to map a given CPU index onto the relevant descriptor. For
-- homogeneous systems this returns NULL.
--
-- @arg cpu_index INT   Index of the CPU whose size we will guess.
-- @ret STRING          A descriptive size ('little', 'mid', 'big', etc) or NULL if we have insufficient information.
SELECT CREATE_FUNCTION(
  'GUESS_CPU_SIZE(cpu_index INT)',
  'STRING',
  '
  SELECT
    IIF((SELECT COUNT(DISTINCT n) FROM internal_ranked_cpus) >= 2, size, null) as size
  FROM internal_ranked_cpus
  LEFT JOIN internal_cpu_sizes USING(n)
  WHERE cpu = $cpu_index;
  '
);

-- TODO(altimin): this should be a view, but currently LIMIT 1 is too slow
-- for Perfetto tables.

-- A view of the of the CPU frequency counter tracks.
-- @column id INT           Alias of `counter.id`.
-- @column type STRING      Alias of `counter.type`.
-- @column ts LONG          Alias of `counter.ts`.
-- @column dur LONG         Duration for this counter.
-- @column freq DOUBLE      CPU frequency, alias of `counter.value`.
-- @column cpu INT          Alias of `cpu_counter_track.cpu`.
CREATE TABLE cpu_frequency AS
SELECT
  counter.id,
  counter.type,
  counter.ts,
  (LEAD(ts) OVER (PARTITION BY cpu ORDER BY ts) -  ts) as dur,
  counter.value as freq,
  track.cpu
FROM cpu_counter_track track
JOIN counter ON track.id = counter.track_id
WHERE track.name = "cpufreq";

CREATE INDEX cpu_frequency_idx ON cpu_frequency(cpu, ts);

-- Compute the average CPU frequency for a given range for a given CPU.
-- @arg cpu_index INT   Index of the CPU whose frequency we will compute.
-- @arg ts LONG         Start of the range.
-- @arg dur LONG        Duration of the range.
-- @ret DOUBLE          Average frequency for the range.
SELECT CREATE_FUNCTION(
'AVERAGE_CPU_FREQUENCY_FOR_RANGE(cpu_index INT, ts LONG, dur LONG)',
'DOUBLE',
'
-- Select all of the relevant counters: all ones which start in the range,
-- plus the last one which started before the range.
WITH
potentially_affected_counters AS (
  SELECT * FROM cpu_frequency
  WHERE cpu = $cpu_index AND ts >= $ts AND ts <= ($ts + $dur)
  UNION ALL
  SELECT * FROM cpu_frequency
  WHERE cpu = $cpu_index AND ts < $ts
  ORDER BY ts DESC
  LIMIT 1
),
affected_counters AS (
  SELECT
    freq,
    SPANS_OVERLAPPING_DUR(ts, dur, $ts, $dur) AS dur
  FROM potentially_affected_counters
)
SELECT
  sum(freq * dur) / sum(dur)
FROM affected_counters
');

