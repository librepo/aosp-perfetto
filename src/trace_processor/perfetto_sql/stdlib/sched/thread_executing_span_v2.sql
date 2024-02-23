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
  thread_state.waker_id,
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
  thread_state.waker_id,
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

CREATE OR REPLACE PERFETTO TABLE _wakeup
AS
SELECT
  s.state,
  r.id,
  r.ts AS ts,
  r.utid AS utid,
  r.waker_id,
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
  r.waker_id,
  r.waker_utid,
  IFNULL(s.ts, thread_end.end_ts) AS end_ts
FROM _first_runnable_state r
LEFT JOIN _first_sleep_state s
  ON s.utid = r.utid
LEFT JOIN _thread_end_ts thread_end
  USING (utid);

CREATE OR REPLACE PERFETTO TABLE _waker_map
AS
WITH
  x AS (
    SELECT
      id AS waker_id, state, max(id) filter(where waker_utid IS NOT NULL AND irq_context != 1) OVER (PARTITION BY utid ORDER BY id) AS id
    FROM thread_state
    WHERE (state = 'R' AND waker_utid IS NOT NULL) OR state = 'Running'
  )
SELECT id, waker_id FROM x WHERE state = 'Running';

CREATE OR REPLACE PERFETTO TABLE _wakeup_chain
AS
SELECT
  IFNULL(_waker_map.id, _wakeup.id) AS parent_node_id,
  IFNULL(LAG(_wakeup.id) OVER (PARTITION BY _wakeup.utid ORDER BY _wakeup.ts), _wakeup.id) AS prev_node_id,
  IFNULL(LAG(_wakeup.end_ts) OVER (PARTITION BY _wakeup.utid ORDER BY _wakeup.ts), trace_start()) AS prev_end_ts,
  IFNULL(LAG(_wakeup.ts) OVER (PARTITION BY _wakeup.utid ORDER BY _wakeup.ts), trace_start()) AS prev_ts,
  IFNULL(LEAD(_wakeup.ts) OVER (PARTITION BY _wakeup.utid ORDER BY _wakeup.ts), trace_end()) AS next_ts,
  _wakeup.id AS node_id,
  _wakeup.ts AS node_ts,
  _wakeup.end_ts - _wakeup.ts AS node_dur,
  IIF(_wakeup.state IS NULL OR _wakeup.state = 'S', 0, 1) AS is_node_kernel,
  _wakeup.utid AS node_utid
FROM _wakeup
JOIN _waker_map USING(waker_id);

include perfetto module graphs.search;

CREATE OR REPLACE PERFETTO TABLE _wakeup_graph
AS
SELECT node_id AS source_node_id, IIF(is_node_kernel AND node_utid != 41, prev_node_id, parent_node_id) AS dest_node_id FROM _wakeup_chain;

CREATE OR REPLACE PERFETTO TABLE _prevs
AS
SELECT g.*, lag(node_id) over(order by node_id) AS prev_node_id
FROM
  graph_reachable_dfs
    !((SELECT node_id AS source_node_id, prev_node_id AS dest_node_id FROM _wakeup_chain), 1247451)
      g;

CREATE OR REPLACE PERFETTO TABLE _roots AS
WITH x AS (
SELECT MAX(id) + 1 AS start_id FROM thread_state
), y AS (
SELECT start_id AS source_node_id, node_id AS dest_node_id FROM _prevs, x
) SELECT * FROM y;

CREATE OR REPLACE PERFETTO TABLE _root_graph AS
WITH x AS (
SELECT * FROM _roots
UNION ALL
SELECT * FROM _wakeup_graph
) SELECT * FROM x
EXCEPT
SELECT parent_node_id AS source_node_id, node_id AS dest_node_id FROM _prevs WHERE parent_node_id IS NOT NULL;

CREATE OR REPLACE PERFETTO TABLE _graph AS
SELECT g.*
FROM
  graph_reachable_dfs
    !(_root_graph, (SELECT MAX(id) + 1 AS start_id FROM thread_state))
      g;

CREATE OR REPLACE PERFETTO TABLE _without_root AS
with x AS (
select parent_node_id AS source_node_id, node_id AS dest_node_id from _graph
except
select * from _roots
) select * from x where source_node_id is not null;

CREATE OR REPLACE PERFETTO TABLE _userspace AS
select g.* from graph_roots!(_without_root) g;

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
    SELECT thread_state.id, thread_state.ts, thread_state.utid, root_node_id
    FROM _userspace
    JOIN x
      ON x.node_id = _userspace.root_node_id
    JOIN thread_state
      ON thread_state.id = _userspace.node_id
    WHERE thread_state.ts >= x.prev_end_ts
  ),
  outside AS (
    SELECT
      thread_state.id,
      max(max(thread_state.ts), x.prev_end_ts) AS ts,
      thread_state.utid,
      root_node_id
    FROM _userspace
    JOIN x
      ON x.node_id = _userspace.root_node_id
    JOIN thread_state
      ON thread_state.id = _userspace.node_id
    WHERE thread_state.ts < x.prev_end_ts
    GROUP BY root_node_id
  ),
  roots AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, thread_state.id AS root_node_id
    FROM _prevs JOIN thread_state ON thread_state.id = _prevs.node_id
  )
SELECT *, 0 AS is_kernel FROM roots
UNION ALL
SELECT *, 0 AS is_kernel FROM inside
UNION ALL
SELECT *, 0 AS is_kernel FROM outside;

create or replace perfetto table _chopped_result_with_dur as
SELECT
  lead(ts) OVER (ORDER BY ts) - ts AS dur,
  _chopped_result.*,
  thread.name AS thread_name
FROM _chopped_result
JOIN thread
  USING (utid);

create or replace perfetto table _kernel_nodes as
select _userspace.* from _userspace
join _wakeup_chain on _wakeup_chain.node_id = _userspace.node_id
where is_node_kernel = 1 AND node_utid != 41;

CREATE OR REPLACE PERFETTO TABLE _kernel_roots AS
WITH x AS (
SELECT MAX(id) + 1 AS start_id FROM thread_state
)
SELECT start_id AS source_node_id, root_node_id AS dest_node_id FROM _kernel_nodes, x
UNION ALL
SELECT root_node_id AS source_node_id, node_id AS dest_node_id FROM _kernel_nodes;

CREATE OR REPLACE PERFETTO TABLE _kernel_root_graph AS
SELECT * FROM _kernel_roots
UNION ALL
SELECT node_id AS source_node_id, parent_node_id AS dest_node_id FROM _wakeup_chain;

CREATE OR REPLACE PERFETTO TABLE _kernel_graph AS
SELECT g.*
FROM
  graph_reachable_dfs
    !(_kernel_root_graph, (SELECT MAX(id) + 1 AS start_id FROM thread_state))
      g;

CREATE OR REPLACE PERFETTO TABLE _kernel_without_root AS
with x AS (
select parent_node_id AS source_node_id, node_id AS dest_node_id from _kernel_graph
except
select * from _kernel_roots
) select * from x where source_node_id is not null;

CREATE OR REPLACE PERFETTO TABLE _kernel AS
select g.* from graph_roots!(_kernel_without_root) g;

CREATE OR REPLACE PERFETTO TABLE _kernel_with_root AS
select _kernel.node_id, _kernel.root_node_id AS kernel_root_node_id, _kernel_nodes.root_node_id from _kernel
join _kernel_nodes ON _kernel_nodes.node_id = _kernel.root_node_id;

CREATE OR REPLACE PERFETTO TABLE _chopped_kernel_result AS
WITH x AS (
    SELECT
      root_wakeup_chain.prev_end_ts AS root_prev_end_ts,
      kernel_wakeup_chain.prev_end_ts AS kernel_prev_end_ts,
      kernel_wakeup_chain.node_ts AS kernel_ts,
      kernel_wakeup_chain.node_id AS kernel_node_id
    FROM _kernel_with_root
    JOIN _wakeup_chain kernel_wakeup_chain ON kernel_wakeup_chain.node_id = _kernel_with_root.node_id
    JOIN _wakeup_chain root_wakeup_chain ON root_wakeup_chain.node_id = _kernel_with_root.root_node_id
), inside AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, _kernel.root_node_id
    FROM _kernel
    JOIN x
      ON x.kernel_node_id = _kernel.node_id
    JOIN thread_state
      ON thread_state.id = _kernel.node_id
    WHERE thread_state.ts >= x.kernel_prev_end_ts AND thread_state.ts >= x.root_prev_end_ts
  ), outside AS (
    SELECT
      thread_state.id,
      max(max(max(thread_state.ts), x.kernel_prev_end_ts), x.root_prev_end_ts) AS ts,
      thread_state.utid,
      _kernel.root_node_id
    FROM _kernel
    JOIN x
      ON x.kernel_node_id = _kernel.node_id
    JOIN thread_state
      ON thread_state.id = _kernel.node_id
    WHERE thread_state.ts < x.kernel_prev_end_ts
    GROUP BY _kernel.node_id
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
    SELECT *, MAX(is_kernel) AS is_kernel_max FROM x GROUP BY root_node_id, ts
  )
SELECT
  lead(ts) OVER (ORDER BY ts) - ts AS dur,
  y.*,
  thread.name AS thread_name
FROM y
JOIN thread
  USING (utid);
