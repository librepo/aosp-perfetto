--
-- Copyright 2020 The Android Open Source Project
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

CREATE VIEW global_gpu_memory_view AS
SELECT
  AndroidGpuMetric_Counter(
    'max', MAX(c.value),
    'min', MIN(c.value),
    'avg', AVG(c.value)
  ) AS proto
FROM counter c
JOIN counter_track t
ON c.track_id = t.id
WHERE t.type = 'counter_track'
AND t.name = 'GPU Memory';

CREATE VIEW proc_gpu_memory_view AS
SELECT
  t.upid,
  AndroidGpuMetric_Counter(
    'max', MAX(c.value),
    'min', MIN(c.value),
    'avg', AVG(c.value)
  ) AS proto
FROM counter c
JOIN process_counter_track t
ON c.track_id = t.id
WHERE t.name = 'GPU Memory'
GROUP BY t.upid;

CREATE VIEW proc_gpu_view AS
SELECT
  AndroidGpuMetric_Process(
    'name', p.name,
    'memory', v.proto
  ) AS proto
FROM process p
JOIN proc_gpu_memory_view v
ON p.upid = v.upid;

CREATE VIEW android_gpu_output AS
SELECT AndroidGpuMetric(
  'processes', (SELECT RepeatedField(proto) FROM proc_gpu_view),
  'memory', (SELECT proto FROM global_gpu_memory_view)
);
