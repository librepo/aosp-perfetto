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

-- TODO: Remove that once TP supports caching + limit constraint.
CREATE TABLE internal_indexed_thread_state AS
SELECT
  id, ts, dur, utid, waker_utid, state
FROM thread_state;

CREATE INDEX internal_indexed_thread_state_ts_idx ON internal_indexed_thread_state(ts);
CREATE INDEX internal_indexed_thread_state_utid_ts_idx ON internal_indexed_thread_state(utid, ts);

SELECT CREATE_VIEW_FUNCTION('INTERNAL_GET_PREVIOUS_THREAD_STATE(utid INT, ts INT)', 'id INT, ts INT, dur INT, waker_utid INT, state STRING',
'
  SELECT
    id, ts, dur, waker_utid, state
  FROM internal_indexed_thread_state
  WHERE utid = $utid AND ts < $ts
  ORDER BY ts DESC
  LIMIT 1
');

-- FIXME
-- @arg thread_state_id INT FIXME
-- @ret INT FIXME
SELECT CREATE_FUNCTION('GET_THREAD_STATE_BLOCK_ID(thread_state_id INT)', 'INT',
'
SELECT
  IIF(previous.ts + previous.dur = current.ts AND previous.state != "S" AND current.waker_utid IS NULL,
    GET_THREAD_STATE_BLOCK_ID(previous.id),
    IIF(current.state != "S", current.id, NULL)
  )
FROM thread_state current
LEFT JOIN INTERNAL_GET_PREVIOUS_THREAD_STATE(current.utid, current.ts) previous
WHERE current.id = $thread_state_id
');
SELECT EXPERIMENTAL_MEMOIZE('GET_THREAD_STATE_BLOCK_ID');

-- FIXME
-- @arg utid INT FIXME
-- @arg ts INT FIXME
-- @ret INT FIXME
SELECT CREATE_FUNCTION('FIND_THREAD_STATE_ID_BY_TIMESTAMP(utid INT, ts INT)', 'INT',
'
  -- To speed this up, instead of filtering on $ts <= ts + dur, we get the last
  -- thread_state starting before given timestamp and check if it ends after it.
  SELECT IIF($ts < ts + dur, id, NULL)
  FROM INTERNAL_GET_PREVIOUS_THREAD_STATE($utid, $ts)
');

-- FIXME
-- @arg thread_state_id INT FIXME
-- @ret INT FIXME
SELECT CREATE_FUNCTION('GET_PARENT_THREAD_STATE_BLOCK(thread_state_id INT)', 'INT',
'
SELECT
  GET_THREAD_STATE_BLOCK_ID(FIND_THREAD_STATE_ID_BY_TIMESTAMP(waker_utid, ts))
FROM thread_state current
WHERE current.id = GET_THREAD_STATE_BLOCK_ID($thread_state_id)
');
SELECT EXPERIMENTAL_MEMOIZE('GET_PARENT_THREAD_STATE_BLOCK');

SELECT CREATE_FUNCTION('INTERNAL_THREAD_STATE_BLOCK_END(thread_state_id INT)', 'INT',
'
SELECT
  IIF(next.state != "S",
    INTERNAL_THREAD_STATE_BLOCK_END(next.id),
    current.ts + current.dur)
FROM thread_state current
JOIN thread_state next ON current.utid = next.utid AND next.ts = current.ts + current.dur
WHERE current.id = $thread_state_id
');
SELECT EXPERIMENTAL_MEMOIZE('INTERNAL_THREAD_STATE_BLOCK_END');

-- FIXME
-- @arg id INT FIXME
-- @column id INT FIXME
-- @column parent_id INT FIXME
-- @column utid INT FIXME
-- @column ts INT FIXME
-- @column dur INT FIXME
SELECT CREATE_VIEW_FUNCTION('THREAD_STATE_BLOCK(id INT)',
'id INT, parent_id INT, utid INT, ts INT, dur INT',
'
SELECT
  $id as id,
  GET_PARENT_THREAD_STATE_BLOCK($id) as parent_id,
  thread_state.utid,
  thread_state.ts,
  INTERNAL_THREAD_STATE_BLOCK_END(id) - thread_state.ts as dur
FROM thread_state
WHERE id = GET_THREAD_STATE_BLOCK_ID($id)
');