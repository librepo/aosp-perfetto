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

CREATE OR REPLACE PERFETTO VIEW _runnable_state
AS
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.utid,
  thread_state.waker_utid
FROM thread_state
WHERE
  thread_state.dur != -1
  AND thread_state.waker_utid IS NOT NULL
  AND (thread_state.irq_context = 0 OR thread_state.irq_context IS NULL);

CREATE OR REPLACE PERFETTO VIEW _first_runnable_state
AS
WITH
  first_state AS (
    SELECT
      MIN(thread_state.id) AS id
    FROM thread_state
    GROUP BY utid
  )
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.utid,
  thread_state.waker_utid
FROM thread_state
JOIN first_state
  USING (id)
WHERE
  thread_state.dur != -1
  AND thread_state.state = 'R'
  AND (thread_state.irq_context = 0 OR thread_state.irq_context IS NULL);

CREATE OR REPLACE PERFETTO VIEW _sleep_state
AS
SELECT
  thread_state.id,
  thread_state.ts,
  thread_state.dur,
  thread_state.state,
  thread_state.blocked_function,
  thread_state.utid
FROM thread_state
WHERE dur != -1 AND (state = 'S' OR state = 'D' OR state = 'I');

CREATE OR REPLACE PERFETTO VIEW _thread_end_ts
AS
SELECT
  MAX(ts) + dur AS end_ts,
  utid
FROM thread_state
WHERE dur != -1
GROUP BY utid;

CREATE OR REPLACE PERFETTO VIEW _first_sleep_state
AS
SELECT
  MIN(s.id) AS id,
  s.ts,
  s.dur,
  s.state,
  s.blocked_function,
  s.utid
FROM _sleep_state s
JOIN _runnable_state r
  ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
GROUP BY s.utid;

DROP TABLE IF EXISTS _wakeup;

CREATE TABLE _wakeup
AS
SELECT
  s.state,
  r.id,
  r.ts AS ts,
  r.utid AS utid,
  r.waker_utid,
  IFNULL(LEAD(s.ts, 1) OVER (PARTITION BY r.utid ORDER BY r.ts), thread_end.end_ts) AS end_ts
FROM _runnable_state r
JOIN _sleep_state s
  ON s.utid = r.utid AND (s.ts + s.dur = r.ts)
LEFT JOIN _thread_end_ts thread_end
  USING (utid)
UNION ALL
SELECT
  NULL AS state,
  r.id,
  r.ts,
  r.utid AS utid,
  r.waker_utid,
  IFNULL(s.ts, thread_end.end_ts) AS end_ts
FROM _first_runnable_state r
LEFT JOIN _first_sleep_state s
  ON s.utid = r.utid
LEFT JOIN _thread_end_ts thread_end
  USING (utid);

DROP INDEX IF EXISTS _wakeup_idx;

CREATE
  INDEX _wakeup_idx
ON _wakeup(waker_utid, ts);


CREATE OR REPLACE PERFETTO TABLE _wakeup_chain
AS
SELECT
  IFNULL(parent.id, child.id) AS parent_node_id,
  IFNULL(LAG(child.id) OVER (PARTITION BY child.utid ORDER BY child.ts), child.id) AS prev_node_id,
  IFNULL(LAG(child.end_ts) OVER (PARTITION BY child.utid ORDER BY child.ts), trace_start()) AS prev_end_ts,
  child.id AS node_id,
  child.ts AS node_ts,
  Child.end_ts - child.ts AS node_dur,
  IIF(child.state = 'S', 0, 1) AS is_node_kernel,
  child.utid AS node_utid
FROM _wakeup parent
JOIN _wakeup child
  ON (
    parent.utid = child.waker_utid
    AND child.ts BETWEEN parent.ts AND parent.end_ts);

include perfetto module graphs.search;

-- CREATE OR REPLACE PERFETTO TABLE _wakeup_graph
-- AS
-- SELECT node_id AS source_node_id, prev_node_id AS dest_node_id FROM _wakeup_chain
-- UNION ALL
-- SELECT node_id AS source_node_id, parent_node_id AS dest_node_id FROM _wakeup_chain;

CREATE OR REPLACE PERFETTO TABLE _wakeup_graph
AS
SELECT node_id AS source_node_id, IIF(is_node_kernel, prev_node_id, parent_node_id) AS dest_node_id FROM _wakeup_chain;

create or replace perfetto table _parents as
SELECT node_id AS source_node_id, parent_node_id AS dest_node_id FROM _wakeup_chain;

CREATE OR REPLACE PERFETTO TABLE _prevs
AS
SELECT g.*, 16013 AS start_node_id
FROM
  graph_reachable_dfs
    !((SELECT node_id AS source_node_id, prev_node_id AS dest_node_id FROM _wakeup_chain), 16013)
      g;

CREATE OR REPLACE PERFETTO TABLE _prevs_parent
AS
SELECT _wakeup_chain.node_id AS root_node_id, _wakeup_chain.parent_node_id AS node_id, _prevs.start_node_id
FROM _prevs
JOIN _wakeup_chain
  USING (node_id);

CREATE OR REPLACE PERFETTO TABLE _children
AS
SELECT _prevs_parent.start_node_id, _prevs_parent.root_node_id, dt.node_id
FROM _prevs_parent
JOIN
  __intrinsic_dfs(
    (SELECT RepeatedField(source_node_id) FROM _wakeup_graph),
    (SELECT RepeatedField(dest_node_id) FROM _wakeup_graph),
    _prevs_parent.node_id)
    dt;

CREATE OR REPLACE PERFETTO TABLE _chopped_result
AS
WITH
  x AS (
    SELECT
      ifnull(
        lag(_wakeup_chain.node_ts + _wakeup_chain.node_dur)
          OVER (PARTITION BY node_utid ORDER BY _wakeup_chain.node_ts),
        trace_start()) AS prev_end_ts,
      _wakeup_chain.node_ts AS ts,
      _wakeup_chain.node_id
    FROM _prevs
    JOIN _wakeup_chain USING(node_id)
  ),
  inside AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, root_node_id, start_node_id
    FROM _children
    JOIN x
      ON x.node_id = _children.root_node_id
    JOIN thread_state
      ON thread_state.id = _children.node_id
    WHERE thread_state.ts >= x.prev_end_ts
  ),
  outside AS (
    SELECT
      thread_state.id,
      max(max(thread_state.ts), x.prev_end_ts) AS ts,
      thread_state.utid,
      root_node_id,
      start_node_id
    FROM _children
    JOIN x
      ON x.node_id = _children.root_node_id
    JOIN thread_state
      ON thread_state.id = _children.node_id
    WHERE thread_state.ts < x.prev_end_ts
    GROUP BY root_node_id
  ),
  roots AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, root_node_id, start_node_id
    FROM _prevs_parent JOIN thread_state ON thread_state.id = _prevs_parent.root_node_id
  )
SELECT *, 0 AS is_kernel FROM roots
UNION ALL
SELECT *, 0 AS is_kernel FROM inside
UNION ALL
SELECT *, 0 AS is_kernel FROM outside;

create or replace perfetto table _chopped_result_with_dur as
SELECT
  lead(ts) OVER (PARTITION BY start_node_id ORDER BY ts) - ts AS dur,
  _chopped_result.*,
  thread.name AS thread_name
FROM _chopped_result
JOIN thread
  USING (utid);
------

create or replace perfetto table _kernel_nodes as
select _children.* from _children
join _wakeup_chain on _wakeup_chain.node_id = _children.node_id
where is_node_kernel = 1;

CREATE OR REPLACE PERFETTO TABLE _kernel_children
AS
SELECT _kernel_nodes.start_node_id, _kernel_nodes.root_node_id, _kernel_nodes.node_id AS kernel_node_id, dt.node_id, dt.parent_node_id
FROM _kernel_nodes
JOIN
  __intrinsic_dfs(
    (SELECT RepeatedField(source_node_id) FROM _parents),
    (SELECT RepeatedField(dest_node_id) FROM _parents),
    _kernel_nodes.node_id)
    dt;

CREATE OR REPLACE PERFETTO TABLE _chopped_kernel_result AS
WITH x AS (
    SELECT
      root_wakeup_chain.prev_end_ts AS root_prev_end_ts,
      kernel_wakeup_chain.prev_end_ts AS kernel_prev_end_ts,
      kernel_wakeup_chain.node_ts AS kernel_ts,
      kernel_wakeup_chain.node_id AS kernel_node_id
    FROM _kernel_nodes
    JOIN _wakeup_chain kernel_wakeup_chain ON kernel_wakeup_chain.node_id = _kernel_nodes.node_id
    JOIN _wakeup_chain root_wakeup_chain ON root_wakeup_chain.node_id = _kernel_nodes.root_node_id
), inside AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, _kernel_children.root_node_id, _kernel_children.start_node_id
    FROM _kernel_children
    JOIN x
      ON x.kernel_node_id = _kernel_children.kernel_node_id
    JOIN thread_state
      ON thread_state.id = _kernel_children.node_id
    WHERE thread_state.ts >= x.kernel_prev_end_ts AND thread_state.ts >= x.root_prev_end_ts
  ), outside AS (
    SELECT
      thread_state.id,
      max(max(max(thread_state.ts), x.kernel_prev_end_ts), x.root_prev_end_ts) AS ts,
      thread_state.utid,
      _kernel_children.root_node_id,
      _kernel_children.start_node_id
    FROM _kernel_children
    JOIN x
      ON x.kernel_node_id = _kernel_children.kernel_node_id
    JOIN thread_state
      ON thread_state.id = _kernel_children.node_id
    WHERE thread_state.ts < x.kernel_prev_end_ts
    GROUP BY _kernel_children.kernel_node_id
  )
select *, 1 AS is_kernel from inside
union all
select *, 1 AS is_kernel from outside;

CREATE OR REPLACE PERFETTO TABLE _chopped_result_with_dur
AS
WITH
  x AS (
    SELECT * FROM _chopped_result
    UNION ALL
    SELECT * FROM _chopped_kernel_result
  ),
  y AS (
    SELECT *, MAX(is_kernel) AS is_kernel_max FROM x GROUP BY start_node_id, root_node_id, ts
  )
SELECT
  lead(ts) OVER (PARTITION BY start_node_id ORDER BY ts) - ts AS dur,
  y.*,
  thread.name AS thread_name
FROM y
JOIN thread
  USING (utid);
