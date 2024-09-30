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

INCLUDE PERFETTO MODULE linux.cpu.utilization.general;

INCLUDE PERFETTO MODULE time.conversion;
INCLUDE PERFETTO MODULE intervals.intersect;

-- Aggregated CPU statistics per each of the provided thread slices.
CREATE PERFETTO MACRO cpu_cycles_per_thread_slice(
  -- Required columns: id, ts, dur, utid. 
  slice_table_with_utid TableOrSubquery
)
-- The returned table has the schema (slice_id UINT32, utid UINT32, millicycles
-- INT64, megacycles INT64, runtime INT64, min_freq INT64, max_freq INT64, 
-- avg_freq INT64).
RETURNS TableOrSubquery AS (
    SELECT 
        id_0 AS slice_id,
        ii.utid,
        cast_int!(SUM(ii.dur * freq / 1000)) AS millicycles,
        cast_int!(SUM(ii.dur * freq / 1000) / 1e9) AS megacycles,
        SUM(ii.dur) AS runtime,
        MIN(freq) AS min_freq,
        MAX(freq) AS max_freq,
        cast_int!(SUM((ii.dur * freq / 1000)) / SUM(ii.dur / 1000)) AS avg_freq
    FROM _interval_intersect!(($slice_table_with_utid, _cpu_freq_per_thread), (utid)) ii
    JOIN _cpu_freq_per_thread f ON f.id = ii.id_1
    GROUP BY slice_id
);