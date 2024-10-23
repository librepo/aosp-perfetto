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

INCLUDE PERFETTO MODULE viz.summary.slices;

CREATE PERFETTO VIEW _all_track_unordered AS
WITH extracted AS (
  SELECT
    t.id,
    t.parent_id,
    t.name,
    EXTRACT_ARG(t.source_arg_set_id, 'child_ordering') AS ordering,
    EXTRACT_ARG(t.source_arg_set_id, 'visualization_order_z_index') AS z_index
  FROM track t
)
SELECT
  t.id,
  t.parent_id,
  t.name,
  t.ordering,
  p.ordering AS parent_ordering,
  t.z_index,
  t.z_index IS NULL AS no_z_index
FROM extracted t
LEFT JOIN extracted p ON t.parent_id = p.id;

CREATE PERFETTO TABLE _all_tracks_ordered AS
WITH lexicographic_and_none AS (
  SELECT
    id, parent_id, name,
    ROW_NUMBER() OVER (ORDER BY parent_id, name) AS order_id
  FROM _all_track_unordered
  WHERE parent_ordering = "lexicographic" OR parent_ordering IS NULL
),
explicit AS (
SELECT
  id, parent_id, name,
  ROW_NUMBER() OVER (ORDER BY parent_id, no_z_index, z_index) AS order_id
FROM _all_track_unordered
WHERE parent_ordering = "explicit"
),
slice_chronological AS (
  SELECT
    t.*,
    min(ts) AS min_ts
  FROM _all_track_unordered t
  JOIN slice s on t.id = s.track_id
  WHERE parent_ordering = "chronological"
  GROUP BY track_id
),
counter_chronological AS (
  SELECT
    t.*,
    min(ts) AS min_ts
  FROM _all_track_unordered t
  JOIN counter s on t.id = s.track_id
  WHERE parent_ordering = "chronological"
  GROUP BY track_id
),
slice_and_counter_chronological AS (
  SELECT t.*, u.min_ts
  FROM _all_track_unordered t
  LEFT JOIN (
    SELECT * FROM slice_chronological 
    UNION ALL
    SELECT * FROM counter_chronological) u USING (id)
  WHERE t.parent_ordering = "chronological"
),
chronological AS (
  SELECT
    id, parent_id, name,
    ROW_NUMBER() OVER (ORDER BY parent_id, min_ts) AS order_id
  FROM slice_and_counter_chronological
),
all_tracks AS (
  SELECT id, parent_id, name, order_id
  FROM lexicographic_and_none
  UNION
  SELECT id, parent_id, name, order_id
  FROM explicit
  UNION
  SELECT id, parent_id, name, order_id
  FROM chronological
)
SELECT t.*, order_id
FROM all_tracks all_t
JOIN track t USING (id)
ORDER BY parent_id, order_id;

CREATE PERFETTO TABLE _thread_track_summary_by_utid_and_name AS
SELECT
  utid,
  t.parent_id,
  t.name,
  -- Only meaningful when track_count == 1.
  t.id as track_id,
  -- Only meaningful when track_count == 1.
  max_depth as max_depth,
  GROUP_CONCAT(t.id) AS track_ids,
  COUNT() AS track_count,
  MIN(order_id) AS order_id
FROM _all_tracks_ordered t
JOIN thread_track USING (id)
JOIN _slice_track_summary USING (id)
GROUP BY utid, t.parent_id, t.name
ORDER BY utid, t.parent_id, order_id;

CREATE PERFETTO TABLE _process_track_summary_by_upid_and_parent_id_and_name AS
SELECT
  t.id,
  t.parent_id,
  upid,
  t.name,
  GROUP_CONCAT(t.id) AS track_ids,
  COUNT() AS track_count,
  MIN(order_id) AS order_id
FROM _all_tracks_ordered t
JOIN process_track USING (id)
JOIN _slice_track_summary USING (id)
GROUP BY upid, t.parent_id, t.name
ORDER BY upid, t.parent_id, order_id;