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

SELECT CREATE_VIEW_FUNCTION('INTERNAL_GET_PREVIOUS_THREAD_STATE(utid INT, ts INT)', 'id INT, ts INT, dur INT, waker_utid INT, state STRING',
'
  SELECT
    id, ts, dur, waker_utid, state
  FROM thread_state
  WHERE utid = $utid AND ts < $ts
  ORDER BY ts DESC
  LIMIT 1
');

SELECT CREATE_FUNCTION('GET_THREAD_STATE_BLOCK(thread_state_id INT)', 'INT',
'
SELECT
  IIF(previous.ts + previous.dur = current.ts AND previous.state != "S" AND current.waker_utid IS NULL,
    GET_THREAD_STATE_BLOCK(previous.id),
    IIF(current.state != "S", current.id, NULL)
  )
FROM thread_state current
LEFT JOIN INTERNAL_GET_PREVIOUS_THREAD_STATE(current.utid, current.ts) previous
WHERE current.id = $thread_state_id
');
SELECT EXPERIMENTAL_MEMOIZE('GET_THREAD_STATE_BLOCK');

SELECT CREATE_FUNCTION('FIND_THREAD_STATE_ID_BY_TIMESTAMP(utid INT, ts INT)', 'INT',
'
  -- To speed this up, instead of filtering on $ts <= ts + dur, we get the last
  -- thread_state starting before given timestamp and check if it ends after it.
  SELECT IIF($ts < ts + dur, id, NULL)
  FROM INTERNAL_GET_PREVIOUS_THREAD_STATE($utid, $ts)
');

SELECT CREATE_FUNCTION('GET_PARENT_THREAD_STATE_BLOCK(thread_state_id INT)', 'INT',
'
SELECT
  GET_THREAD_STATE_BLOCK(FIND_THREAD_STATE_ID_BY_TIMESTAMP(waker_utid, ts))
FROM thread_state current
WHERE current.id = GET_THREAD_STATE_BLOCK($thread_state_id)
');
SELECT EXPERIMENTAL_MEMOIZE('GET_PARENT_THREAD_STATE_BLOCK');

CREATE TABLE thread_state_block AS
WITH blocks AS (
  SELECT
    GET_THREAD_STATE_BLOCK(id) as id,
    utid,
    min(ts) as start_ts,
    max(ts + dur) as end_ts,
    count(1) as thread_state_count
  FROM thread_state
  GROUP BY id, utid
  HAVING id is not NULL
)
SELECT
  id,
  GET_PARENT_THREAD_STATE_BLOCK(id) as parent_block_id,
  utid,
  start_ts as ts,
  end_ts - start_ts as dur,
  thread_state_count
FROM blocks;

CREATE INDEX thread_state_block_id_idx ON thread_state_block(id);
CREATE INDEX thread_state_block_ts_idx ON thread_state_block(ts);
CREATE INDEX thread_state_block_parent_task_id_idx ON thread_state_block(parent_task_id);