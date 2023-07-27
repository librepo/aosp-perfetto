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

CREATE TABLE server_service_create
AS
SELECT ts, dur, track_id, STR_SPLIT(name, '=', 1) AS token
FROM slice
WHERE name LIKE 'scheduleCreateService.%';

CREATE TABLE client_service_create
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

-- Fix backward compat
CREATE TABLE server_service_bind
AS
SELECT ts,
       dur,
       track_id,
       STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
       STR_SPLIT(STR_SPLIT(name, 'bindSeq=', 1), ' ', 0) AS bind_seq
FROM slice
WHERE name LIKE 'scheduleBindService.%';

CREATE TABLE client_service_bind
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
  STR_SPLIT(STR_SPLIT(name, 'act=', 1), ' ', 0) AS act,
  STR_SPLIT(STR_SPLIT(name, 'cmp=', 1), ' ', 0) AS cmp,
  STR_SPLIT(STR_SPLIT(name, 'flg=', 1), ' ', 0) AS flg,
  STR_SPLIT(STR_SPLIT(name, 'bindSeq=', 1), '}', 0) AS bind_seq,
  name
FROM slice
WHERE name LIKE 'serviceBind:%';

CREATE TABLE server_service_stop
AS
SELECT ts, dur, track_id, STR_SPLIT(name, '=', 1) AS token
FROM slice
WHERE name LIKE 'scheduleStopService.%';

CREATE TABLE client_service_stop
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, ': ', 1), ' ', 0) AS token
FROM slice
WHERE name LIKE 'serviceStop:%';

CREATE TABLE server_service_start
AS
SELECT ts,
       dur,
       track_id,
       STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
       STR_SPLIT(STR_SPLIT(name, 'startId=', 1), ' ', 0) AS start_id
FROM slice
WHERE name LIKE 'scheduleServiceArgs.%';

CREATE TABLE client_service_start
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
  STR_SPLIT(STR_SPLIT(name, 'act=', 1), ' ', 0) AS act,
  STR_SPLIT(STR_SPLIT(name, 'cmp=', 1), ' ', 0) AS cmp,
  STR_SPLIT(STR_SPLIT(name, 'flg=', 1), ' ', 0) AS flg,
  STR_SPLIT(STR_SPLIT(name, 'startId=', 1), ' ', 0) AS start_id
FROM slice
WHERE name LIKE 'serviceStart:%';


SELECT IMPORT('android.binder');
DROP TABLE IF EXISTS server_service_bind;
CREATE TABLE server_service_bind
AS
SELECT ts,
       dur,
       track_id,
       STR_SPLIT(name, 'bindSeq=', 1) AS bind_seq
FROM slice
WHERE name LIKE 'requestServiceBinding=%';

DROP TABLE IF EXISTS client_service_bind;
CREATE TABLE client_service_bind
AS
SELECT
  ts,
  dur,
  track_id,
  STR_SPLIT(STR_SPLIT(name, 'token=', 1), ' ', 0) AS token,
  STR_SPLIT(STR_SPLIT(name, 'act=', 1), ' ', 0) AS act,
  STR_SPLIT(STR_SPLIT(name, 'cmp=', 1), ' ', 0) AS cmp,
  STR_SPLIT(STR_SPLIT(name, 'flg=', 1), ' ', 0) AS flg,
  STR_SPLIT(STR_SPLIT(name, 'bindSeq=', 1), '}', 0) AS bind_seq,
  name
FROM slice
WHERE name LIKE 'serviceBind:%';
