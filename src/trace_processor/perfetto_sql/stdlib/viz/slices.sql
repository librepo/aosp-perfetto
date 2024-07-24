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

include perfetto module graphs.scan;

create perfetto macro _viz_slice_self_dur(
  inits TableOrSubquery
)
select id, parent_id as parentId, name, self_dur
from _graph_aggregating_scan!(
  (
    select id as source_node_id, parent_id as dest_node_id
    from slice
    where parent_id is not null
  ),
  (select s.id, s.dur, s.dur as self_dur from $inits),
  (dur, self_dur),
  (
    with agg as (
      select t.id, sum(t.dur) as child_dur
      from $table t
      group by id
    )
    select a.id, s.dur, s.dur - a.child_dur as self_dur
    from agg a
    join slice s using (id)
  )
) g
join slice s using (id);
