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

-- sqlformat file off
-- This file is case-sensitive.

INCLUDE PERFETTO MODULE graphs.scan;
INCLUDE PERFETTO MODULE slices.with_context;

CREATE OR REPLACE PERFETTO TABLE _mq_send
AS
SELECT DISTINCT slice_out AS parent_id, slice_in AS id
FROM slice
JOIN flow ON slice_out = slice.id
WHERE slice.name = 'message_queue_send';

CREATE OR REPLACE PERFETTO TABLE _mq_receive
AS
SELECT DISTINCT slice_out AS parent_id, slice_in AS id
FROM slice
JOIN flow ON slice.id = flow.slice_in
WHERE slice.name = 'message_queue_receive';

CREATE OR REPLACE PERFETTO TABLE _mq_stack_edge
AS
SELECT r.parent_id AS parent_id, slice.id
FROM slice
JOIN ancestor_slice(slice.id) anc
JOIN flow
  ON anc.id = flow.slice_in
JOIN _mq_receive r ON r.id = anc.id
WHERE anc.name = 'message_queue_receive' AND slice.name = 'message_queue_send';

CREATE OR REPLACE PERFETTO TABLE _mq_root
AS
WITH
  x AS (
    SELECT id FROM slice WHERE name = 'message_queue_send' EXCEPT SELECT id FROM _mq_stack_edge
  )
SELECT id FROM slice WHERE name = 'message_queue_send' AND parent_id IS NULL UNION SELECT id FROM x;

CREATE OR REPLACE PERFETTO TABLE _mq_non_root_edge
AS
SELECT * FROM _mq_send UNION SELECT * FROM _mq_stack_edge;

CREATE OR REPLACE PERFETTO TABLE _mq
AS
SELECT * FROM _mq_non_root_edge
UNION ALL
SELECT NULL AS parent_id, id FROM _mq_root;

CREATE OR REPLACE PERFETTO TABLE _mq_leaf AS
SELECT parent.* FROM _mq parent
LEFT JOIN _mq child ON parent.id = child.parent_id
WHERE child.id IS NULL;

CREATE OR REPLACE PERFETTO TABLE _mq_reverse
AS
SELECT id AS parent_id, parent_id AS id FROM _mq_non_root_edge
UNION ALL
SELECT NULL AS parent_id, id FROM _mq_leaf;

CREATE OR REPLACE PERFETTO TABLE _mq_with_names
AS
SELECT
  thread_slice.ts, thread_slice.track_id, _mq.id, _mq.parent_id, FORMAT("process=%s. thread=%s", thread_slice.process_name, thread_slice.thread_name) AS name
FROM _mq
JOIN thread_slice
  USING (id);

CREATE OR REPLACE PERFETTO TABLE _mq_with_names_reverse
AS
SELECT
  thread_slice.ts, thread_slice.track_id, _mq.id, _mq.parent_id, FORMAT("process=%s. thread=%s", thread_slice.process_name, thread_slice.thread_name) AS name
FROM _mq_reverse _mq
JOIN thread_slice
  USING (id);

CREATE or replace
  PERFETTO MACRO _viz_mq_ancestor_agg(edges TableOrSubQuery, with_names TableOrSubQuery, inits TableOrSubquery, source_node_id Expr, dest_node_id Expr)
RETURNS TableOrSubquery
AS (
  WITH
    x AS (
      SELECT *
      FROM
        graph_reachable_dfs
          !((SELECT $source_node_id AS source_node_id, $dest_node_id AS dest_node_id FROM $edges),
            (SELECT id AS node_id FROM $inits))
    ),
    leaf AS (
      SELECT parent.*
      FROM x parent
      LEFT JOIN x child
        ON parent.node_id = child.parent_node_id
      WHERE child.node_id IS NULL
    ),
    internal AS (
      SELECT node_id, parent_node_id FROM x EXCEPT SELECT node_id, parent_node_id FROM leaf
    ),
    fixed_up AS (
      SELECT node_id, parent_node_id, 1 AS self_count FROM leaf
      UNION ALL
      SELECT node_id, parent_node_id, 0 AS self_count FROM internal
    )
  SELECT DISTINCT node_id AS id, parent_node_id AS parentId, name, self_count
  FROM fixed_up
  JOIN $with_names
    ON id = node_id
);
