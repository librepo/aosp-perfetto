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
-- distributed under the License is distributed ON an "AS IS" BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.

INCLUDE PERFETTO MODULE android.memory.heap_graph.helpers;

INCLUDE PERFETTO MODULE android.memory.heap_graph.raw_dominator_tree;

CREATE PERFETTO TABLE _heap_graph_dominator_path_hashes AS
SELECT
  *
FROM _heap_graph_type_path_hash!((
  SELECT id, idom_id AS parent_id
  FROM _raw_heap_graph_dominator_tree
));

CREATE PERFETTO TABLE _heap_graph_dominator_path_hashes_aggregated AS
SELECT
  *
FROM _heap_graph_path_hash_aggregate!(_heap_graph_dominator_path_hashes);

CREATE PERFETTO TABLE _heap_graph_dominator_class_tree AS
SELECT
  *
FROM _heap_graph_path_hashes_to_class_tree!(
  _heap_graph_dominator_path_hashes_aggregated
);

CREATE PERFETTO TABLE _heap_graph_dominator_object_references AS
SELECT path_hash, COUNT(DISTINCT outgoing.id) AS outgoing_reference_count,
   COUNT(DISTINCT incoming.id) AS incoming_reference_count,
   c.name AS class_name, o.*
FROM _heap_graph_dominator_path_hashes h
JOIN heap_graph_object o
  ON h.id = o.id
JOIN heap_graph_class c
  ON o.type_id = c.id
JOIN heap_graph_reference outgoing
  ON outgoing.owner_id = o.id
JOIN heap_graph_reference incoming
  ON incoming.owned_id = o.id
GROUP BY o.id, path_hash
ORDER BY outgoing_reference_count DESC;

CREATE PERFETTO TABLE _heap_graph_dominator_incoming_references AS
SELECT path_hash, c.name AS class_name, r.field_name, r.field_type_name, src.*
FROM _heap_graph_dominator_path_hashes h
JOIN heap_graph_reference r
  ON r.owned_id = dst.id
JOIN heap_graph_object src
  ON src.id = r.owner_id
JOIN heap_graph_object dst
  ON h.id = dst.id
JOIN heap_graph_class c
  ON src.type_id = c.id;

CREATE PERFETTO TABLE _heap_graph_dominator_outgoing_references AS
SELECT path_hash, c.name AS class_name, r.field_name, r.field_type_name, dst.*
FROM _heap_graph_dominator_path_hashes h
JOIN heap_graph_reference r
 ON r.owner_id = src.id
JOIN heap_graph_object src
 ON h.id = src.id
JOIN heap_graph_object dst
 ON dst.id = r.owned_id
JOIN heap_graph_class c
 ON dst.type_id = c.id;
