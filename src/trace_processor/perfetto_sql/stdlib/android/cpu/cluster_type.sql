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

-- Uses cluster_id which has been calculated using the cpu_capacity in order
-- to determine the cluster type for cpus with 2 or 3 clusters
-- indicating whether they are "little" or "big", or "little",
-- "mid" or "big" respectively.
CREATE PERFETTO TABLE _two_core AS
SELECT
  0 AS cluster_id,
  'little' AS cluster_type
UNION
SELECT
  1 AS cluster_id,
  'big' AS cluster_type;

CREATE PERFETTO TABLE _three_core AS
SELECT
  0 AS cluster_id,
  'little' AS cluster_type
UNION
SELECT
  1 AS cluster_id,
  'mid' AS cluster_type
UNION
SELECT
  2 AS cluster_id,
  'big' AS cluster_type;

-- Stores the mapping of a cpu to its cluster type - e.g. little, mid, big
-- This cluster type is determined by initially using cpu_capacity from sysfs 
-- and grouping clusters with identical capacities, ordered by size. 
-- In the case that capacities are not present, max frequency is used instead
CREATE PERFETTO TABLE android_cpu_cluster_mapping (
  -- Alias of cpu.ucpu
  ucpu INT,
  -- The cluster type of the CPU
  cluster_type STRING
) AS
WITH
  cluster_count AS (
    SELECT
      COUNT(DISTINCT cluster_id) as cnt
    FROM
      cpu
  )
SELECT
  ucpu,
  COALESCE(_two_core.cluster_type, _three_core.cluster_type) AS cluster_type
FROM
  cpu
  JOIN cluster_count
  LEFT JOIN _two_core ON _two_core.cluster_id = cpu.cluster_id
  AND cluster_count.cnt = 2
  LEFT JOIN _three_core ON _three_core.cluster_id = cpu.cluster_id
  AND cluster_count.cnt = 3;