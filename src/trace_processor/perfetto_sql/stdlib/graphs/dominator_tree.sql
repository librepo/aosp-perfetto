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

-- TODO 
--
-- @column node_id            The node 
-- @column dominator_node_id  Number of open segments.
CREATE PERFETTO MACRO dominator_tree(
  -- Table or subquery containing the 
  graph_table TableOrSubquery,
  -- Column containing interval starts (usually `ts`).
  node_id Expr,
)
RETURNS TableOrSubquery AS
(
  SELECT dt.node_id, dt.dominator_node_id
  FROM __intrinsic_dominator_tree(
    (SELECT repeated_field(source_node_id) FROM TableOrSubquery),
    (SELECT repeated_field(dest_node_id) FROM TableOrSubquery),
    node_id
  )
);
