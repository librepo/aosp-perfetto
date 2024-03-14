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

-- Convert the DDR count to rate so span_join won't overestimate.
CREATE PERFETTO VIEW wattson_ddr_rate(
  -- Timestamp of a DDR section.
  ts LONG,
  -- Duration of a DDR section.
  dur LONG,
  -- Rate of DDR accesses in a section (i.e. count / dur).
  ddr_rate_ghz INT
)
AS
SELECT
  ts,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  value / (lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts) AS ddr_rate_ghz
FROM counter AS c
INNER JOIN counter_track AS t
  ON c.track_id = t.id
WHERE t.name = "arm_dsu_0/bus_access/_cpu0";

-- Convert the L3 count to rate so span_join won't overestimate.
CREATE PERFETTO VIEW wattson_l3_rate(
  -- Timestamp of a L3 section.
  ts LONG,
  -- Duration of a L3 section.
  dur LONG,
  -- Rate of L3 accesses in a section (i.e. count / dur).
  l3_rate_ghz INT
)
AS
SELECT
  ts,
  lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts AS dur,
  value / (lead(ts) OVER (PARTITION BY track_id ORDER BY ts) - ts) AS l3_rate_ghz
FROM counter AS c
INNER JOIN counter_track AS t
  ON c.track_id = t.id
WHERE t.name = "arm_dsu_0/l3d_cache/_cpu0";

