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

-- Details of all Service#onCreate dispatched events.
CREATE PERFETTO VIEW server_service_create (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING
)
AS
SELECT ts, dur, track_id, STR_SPLIT(name, '=', 1) AS token
FROM slice
WHERE name LIKE 'scheduleCreateService.%';

-- Details of all Service#onCreate received events.
CREATE PERFETTO VIEW client_service_create (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING,
  -- Class name of the Service.
  class_name STRING,
  -- Stringified Intent object of the Service.
  intent STRING
)
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, '=', 1), ' ', 0) AS token,
  STR_SPLIT(STR_SPLIT(name, '=', 2), ' ', 0) AS class_name,
  STR_SPLIT(STR_SPLIT(name, '=', 4), '}', 0) AS intent
FROM slice
WHERE name LIKE 'serviceCreate:%';

-- Details of all Service#onBind dispatched events.
CREATE PERFETTO VIEW server_service_bind (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING,
  -- Unique bind request id.
  bind_seq INT
)
AS
SELECT ts,
       dur,
       track_id,
       STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
       CAST(STR_SPLIT(STR_SPLIT(name, 'bindSeq=', 1), ' ', 0) AS INT) AS bind_seq
FROM slice
WHERE name LIKE 'scheduleBindService.%';

-- Details of all Service#onBind received events.
CREATE PERFETTO VIEW client_service_bind (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING,
  -- Intent action of the service.
  act STRING,
  -- Component of the Service.
  cmp STRING,
  -- Service bind flags.
  flg STRING,
  -- Unique bind request id.
  bind_seq INT
)
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
  STR_SPLIT(STR_SPLIT(name, 'act=', 1), ' ', 0) AS act,
  STR_SPLIT(STR_SPLIT(name, 'cmp=', 1), ' ', 0) AS cmp,
  STR_SPLIT(STR_SPLIT(name, 'flg=', 1), ' ', 0) AS flg,
  STR_SPLIT(STR_SPLIT(name, 'bindSeq=', 1), '}', 0) AS bind_seq
FROM slice
WHERE name LIKE 'serviceBind:%';

-- Details of all Service#onStop dispatched events.
CREATE PERFETTO VIEW server_service_stop (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING
)
AS
SELECT ts, dur, track_id, STR_SPLIT(name, '=', 1) AS token
FROM slice
WHERE name LIKE 'scheduleStopService.%';

-- Details of all Service#onStop received events.
CREATE PERFETTO VIEW client_service_stop (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING
)
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, ': ', 1), ' ', 0) AS token
FROM slice
WHERE name LIKE 'serviceStop:%';

-- Details of all Service#onStart dispatched events.
CREATE PERFETTO VIEW server_service_start (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING,
  -- Unique start request id.
  start_id INT
)
AS
SELECT ts,
       dur,
       track_id,
       STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
       CAST(STR_SPLIT(STR_SPLIT(name, 'startId=', 1), ' ', 0) AS INT) AS start_id
FROM slice
WHERE name LIKE 'scheduleServiceArgs.%';

-- Details of all Service#onStart received events.
CREATE PERFETTO VIEW client_service_start (
  -- Timestamp the event was dispatched.
  ts INT,
  -- Duration of the event.
  dur INT,
  -- Track id of the thread that received the event.
  track_id INT,
  -- Binder token.
  token STRING,
  -- Intent action of the service.
  act STRING,
  -- Component of the Service.
  cmp STRING,
  -- Service bind flags.
  flg STRING,
  -- Unique start request id.
  start_id INT
)
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
  STR_SPLIT(STR_SPLIT(name, 'act=', 1), ' ', 0) AS act,
  STR_SPLIT(STR_SPLIT(name, 'cmp=', 1), ' ', 0) AS cmp,
  STR_SPLIT(STR_SPLIT(name, 'flg=', 1), ' ', 0) AS flg,
  CAST(STR_SPLIT(STR_SPLIT(name, 'startId=', 1), ' ', 0) AS INT) AS start_id
FROM slice
WHERE name LIKE 'serviceStart:%' AND COALESCE(STR_SPLIT(STR_SPLIT(name, 'taskRemoved=', 1), '}', 0), 'false') = 'false';
