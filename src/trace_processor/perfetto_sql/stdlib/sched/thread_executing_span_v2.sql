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
      id AS waker_id, state, max(id) filter(where waker_utid IS NOT NULL AND (irq_context != 1 OR irq_context IS NULL)) OVER (PARTITION BY utid ORDER BY id) AS id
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

------

INCLUDE PERFETTO MODULE graphs.search;

CREATE OR REPLACE PERFETTO TABLE _userspace
AS
SELECT g.*
FROM
  graph_reachable_dfs_bounded
    !(
      (
        SELECT
          node_id AS source_node_id,
          IIF(is_node_kernel AND node_utid != 579, prev_node_id, parent_node_id) AS dest_node_id
        FROM _wakeup_chain
      ),
      (
        SELECT node_id, node_id AS start_node_id, prev_node_id AS end_node_id
        FROM _wakeup_chain
        WHERE node_utid = 579
      ))
      g;

CREATE OR REPLACE PERFETTO TABLE _chopped_result
AS
WITH
  _prevs AS (
    SELECT node_id, node_id AS start_node_id, prev_node_id AS end_node_id, node_utid
    FROM _wakeup_chain
  ),x AS (
    SELECT
      ifnull(
        lag(_wakeup_chain.node_ts + _wakeup_chain.node_dur)
          OVER (PARTITION BY _wakeup_chain.node_utid ORDER BY _wakeup_chain.node_ts),
        trace_start()) AS prev_end_ts,
      _wakeup_chain.node_ts AS ts,
      _wakeup_chain.node_id,
      _wakeup_chain.node_utid
    FROM _prevs
    JOIN _wakeup_chain USING(node_id)
  ),
  inside AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, root_node_id, node_utid AS root_utid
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
      root_node_id,
      node_utid AS root_utid
    FROM _userspace
    JOIN x
      ON x.node_id = _userspace.root_node_id
    JOIN thread_state
      ON thread_state.id = _userspace.node_id
    WHERE thread_state.ts < x.prev_end_ts
    GROUP BY root_node_id, node_utid
  ),
  roots AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, thread_state.id AS root_node_id, thread_state.utid AS root_utid
    FROM _prevs
    JOIN thread_state
      ON thread_state.id = _prevs.node_id
  )
SELECT *, 0 AS is_kernel FROM roots
UNION ALL
SELECT *, 0 AS is_kernel FROM inside
UNION ALL
SELECT *, 0 AS is_kernel FROM outside;

CREATE OR REPLACE PERFETTO TABLE _chopped_result_with_dur
AS
SELECT
  lead(ts) OVER (PARTITION BY root_utid ORDER BY ts) - ts AS dur,
  _chopped_result.*,
  thread.name AS thread_name
FROM _chopped_result
JOIN thread
  USING (utid);

CREATE OR REPLACE PERFETTO TABLE _kernel_graph
AS
SELECT g.*
FROM
  graph_reachable_dfs_bounded
    !((SELECT node_id AS source_node_id, parent_node_id AS dest_node_id FROM _wakeup_chain),
      (
        SELECT
          _userspace.root_node_id,
          _userspace.node_id,
          _wakeup_chain.node_id AS start_node_id,
          _wakeup_chain.prev_node_id AS end_node_id
        FROM _userspace
        JOIN _wakeup_chain
          ON _wakeup_chain.node_id = _userspace.node_id
        WHERE is_node_kernel = 1 AND node_utid != 579
      ))g;

CREATE OR REPLACE PERFETTO TABLE _kernel
AS
WITH
  _kernel_nodes AS (
    SELECT
      _userspace.root_node_id,
      _userspace.node_id,
      _wakeup_chain.node_id AS start_node_id,
      _wakeup_chain.prev_node_id AS end_node_id,
      _wakeup_chain.node_utid AS root_utid
    FROM _userspace
    JOIN _wakeup_chain
      ON _wakeup_chain.node_id = _userspace.node_id
    WHERE is_node_kernel = 1
  )
SELECT _kernel_nodes.root_node_id, _kernel_graph.node_id, _kernel_nodes.root_utid
FROM _kernel_graph
JOIN _kernel_nodes
  ON _kernel_nodes.node_id = _kernel_graph.root_node_id
ORDER BY _kernel_graph.node_id;

CREATE OR REPLACE PERFETTO TABLE _kernel_bounds
AS
SELECT
  _kernel.root_node_id,
  _kernel.node_id,
  root_wakeup_chain.node_utid AS root_utid,
  kernel_wakeup_chain.node_ts AS kernel_ts,
  kernel_wakeup_chain.node_id AS kernel_node_id,
  kernel_wakeup_chain.prev_end_ts AS kernel_prev_end_ts,
  max(kernel_wakeup_chain.prev_end_ts, root_wakeup_chain.prev_end_ts) AS prev_end_ts
FROM _kernel
JOIN _wakeup_chain kernel_wakeup_chain
  ON kernel_wakeup_chain.node_id = _kernel.node_id
JOIN _wakeup_chain root_wakeup_chain
  ON root_wakeup_chain.node_id = _kernel.root_node_id
ORDER BY kernel_node_id;


CREATE OR REPLACE PERFETTO TABLE _chopped_kernel_result AS
WITH inside AS (
    SELECT thread_state.id, thread_state.ts, thread_state.utid, x.root_node_id, x.root_utid
    FROM _kernel_bounds x
    JOIN thread_state
      ON thread_state.id = x.node_id
    WHERE thread_state.ts >= x.prev_end_ts
  ), outside AS (
    SELECT
      thread_state.id,
      max(max(thread_state.ts), x.prev_end_ts) AS ts,
      thread_state.utid,
      x.root_node_id,
      x.root_utid
    FROM _kernel_bounds x
    JOIN thread_state
      ON thread_state.id = x.node_id
    WHERE thread_state.ts < x.kernel_prev_end_ts
    GROUP BY x.node_id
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
  lead(ts) OVER (PARTITION BY root_utid ORDER BY ts) - ts AS dur,
  y.*,
  thread.name AS thread_name
FROM y
JOIN thread
  USING (utid);
