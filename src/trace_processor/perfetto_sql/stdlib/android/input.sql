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

CREATE PERFETTO TABLE _input_message_sent
AS
SELECT
  STR_SPLIT(STR_SPLIT(slice.name, '=', 3), ')', 0) AS event_type,
  STR_SPLIT(STR_SPLIT(slice.name, '=', 2), ',', 0) AS event_seq,
  STR_SPLIT(STR_SPLIT(slice.name, '=', 1), ',', 0) AS event_channel,
  thread.tid,
  thread.name AS thread_name,
  process.pid,
  process.name AS process_name,
  slice.ts,
  slice.dur,
  slice.track_id
FROM slice
JOIN thread_track
  ON thread_track.id = slice.track_id
JOIN thread
  USING (utid)
JOIN process
  USING (upid)
WHERE slice.name LIKE 'sendMessage(%';

CREATE PERFETTO TABLE _input_message_received
AS
SELECT
  STR_SPLIT(STR_SPLIT(slice.name, '=', 3), ')', 0) AS event_type,
  STR_SPLIT(STR_SPLIT(slice.name, '=', 2), ',', 0) AS event_seq,
  STR_SPLIT(STR_SPLIT(slice.name, '=', 1), ',', 0) AS event_channel,
  thread.tid,
  thread.name AS thread_name,
  process.pid,
  process.name AS process_name,
  slice.ts,
  slice.dur,
  slice.track_id
FROM slice
JOIN thread_track
  ON thread_track.id = slice.track_id
JOIN thread
  USING (utid)
JOIN process
  USING (upid)
WHERE slice.name LIKE 'receiveMessage(%';

CREATE PERFETTO TABLE android_input_latency (
  -- Startup id.
  round_trip_dur INT,
  -- Startup id.
  finish_dur INT,
  -- Startup id.
  receive_dur INT,
  -- Startup id.
  handle_dur INT,
  -- Startup id.
  ack_dur INT,
  -- Startup id.
  track_id INT,
  -- Startup id.
  tid INT,
  -- Startup id.
  thread_name INT,
  -- Startup id.
  pid INT,
  -- Startup id.
  process_name INT,
  -- Startup id.
  event_type INT,
  -- Startup id.
  event_seq INT,
  -- Startup id.
  event_channel INT,
  -- Startup id.
  ts INT,
  -- Startup id.
  dur INT
  )
AS
SELECT
  finish_ack.ts - dispatch.ts AS round_trip_dur,
  finish.ts - dispatch.ts AS finish_dur,
  receive.ts - dispatch.ts AS receive_dur,
  finish.ts - receive.ts AS handle_dur,
  finish_ack.ts - finish.ts AS ack_dur,
  finish.track_id,
  finish.tid,
  finish.thread_name,
  finish.pid,
  finish.process_name,
  dispatch.event_type,
  dispatch.event_seq,
  dispatch.event_channel,
  dispatch.ts,
  dispatch.dur
FROM (SELECT * FROM _input_message_sent WHERE thread_name = 'InputDispatcher') dispatch
LEFT JOIN (SELECT * FROM _input_message_received WHERE event_type != '0x2') receive
  ON
    REPLACE(receive.event_channel, '(client)', '(server)') = dispatch.event_channel
    AND dispatch.event_seq = receive.event_seq
LEFT JOIN (SELECT * FROM _input_message_sent WHERE thread_name != 'InputDispatcher') finish
  ON
    REPLACE(finish.event_channel, '(client)', '(server)') = dispatch.event_channel
    AND dispatch.event_seq = finish.event_seq
LEFT JOIN (SELECT * FROM _input_message_received WHERE event_type = '0x2') finish_ack
  ON finish_ack.event_channel = dispatch.event_channel AND dispatch.event_seq = finish_ack.event_seq
ORDER BY round_trip_dur DESC;
