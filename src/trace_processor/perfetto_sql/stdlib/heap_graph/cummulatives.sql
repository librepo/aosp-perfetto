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

INCLUDE PERFETTO MODULE graphs.scan;
INCLUDE PERFETTO MODULE heap_graph.min_depth_tree;

create or replace perfetto table _heap_graph_object_root_path_hashes as
select *
from _graph_scan!(
  (
    select parent_id as source_node_id, id as dest_node_id
    from heap_graph_object_shortest_path s
    where s.parent_id IS NOT NULL
  ),
  (
    select
      s.id as id,
      hash(o.type_id, ifnull(o.root_type, '')) as path_hash,
      0 as parent_path_hash
    from heap_graph_object_shortest_path s
    JOIN heap_graph_object o USING (id)
    where s.parent_id IS NULL
  ),
  (path_hash, parent_path_hash),
  (
    select
      t.id,
      hash(t.path_hash, o.type_id) as path_hash,
      t.path_hash AS parent_path_hash
    FROM $table t
    JOIN heap_graph_object o USING (id)
  )
);

create or replace perfetto table _heap_graph_collapsed as
with x as (
  select
    path_hash,
    parent_path_hash,
    coalesce(
      c.deobfuscated_name || ' [' || o.root_type || ']',
      c.name || ' [' || o.root_type || ']',
      c.deobfuscated_name,
      c.name
    ) as name,
    count() as self_count,
    sum(o.self_size) as self_size,
    sum(o.native_size > 0) as self_native_count,
    sum(o.native_size) as self_native_size
  from _heap_graph_object_root_path_hashes
  join heap_graph_object o using (id)
  join heap_graph_class c on o.type_id = c.id
  group by path_hash
)
select
  hash(path_hash, 'native', '') as path_hash,
  path_hash as parent_path_hash,
  '[native] ' || x.name as name,
  sum(x.self_native_count) as self_count,
  sum(x.self_native_size) as self_size
from x
where x.self_native_size > 0
group by path_hash
union all
select path_hash, parent_path_hash, name, self_count, self_size from x
order by path_hash;

create or replace perfetto table _heap_graph_collapsed_ids as
select
  c._auto_id as id,
  p._auto_id as parent_id,
  c.name,
  c.self_count,
  c.self_size
from _heap_graph_collapsed c
left join _heap_graph_collapsed p on c.parent_path_hash = p.path_hash;

-- TODO
create or replace perfetto table _heap_graph_cumulatives as
select id, cummulative_count, cummulative_size
from _graph_scan!(
  (
    select id as source_node_id, parent_id as dest_node_id
    from _heap_graph_collapsed_ids
    where parent_id is not null
  ),
  (
    select
      p.id as id,
      p.self_count as cumulative_count,
      p.self_size as cumulative_size
    from _heap_graph_collapsed_ids p
    left join _heap_graph_collapsed_ids c on p.id = c.parent_id
    where c.id IS NULL
  ),
  (cumulative_count, cumulative_size),
  (
    with x as (
      select
        id,
        sum(t.cumulative_count) as child_count,
        sum(t.cumulative_size) as child_size
      from $table t
      group by 1
    )
    select
      x.id,
      x.child_count + c.self_count as cumulative_count,
      x.child_size + c.self_size as cumulative_size
    from x
    join _heap_graph_collapsed_ids c using (id)
  )
);
