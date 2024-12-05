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

INCLUDE PERFETTO MODULE slices.with_context;

CREATE PERFETTO TABLE _lyric_graph_slices
AS
SELECT
  SUBSTR(STR_SPLIT(name, ':', 0), 6) AS node,
  STR_SPLIT(STR_SPLIT(name, ':', 1), ' (', 0) AS port_group,
  CAST(STR_SPLIT(STR_SPLIT(name, '(frame', 1), ')', 0) AS INT) AS frame_number,
  CAST(STR_SPLIT(STR_SPLIT(name, 'cam', 1), '_', 0) AS INT) AS cam_id,
  thread_name,
  id,
  ts,
  dur,
  track_id,
  utid
FROM thread_slice
WHERE name GLOB 'cam*_*:* (frame *)' AND dur != -1;
