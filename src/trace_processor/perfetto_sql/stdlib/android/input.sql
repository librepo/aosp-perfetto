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

CREATE TABLE internal_input_message_sent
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

CREATE TABLE internal_input_message_received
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

CREATE VIEW input_dispatched
AS
SELECT * FROM internal_input_message_sent WHERE thread_name = 'InputDispatcher';

CREATE VIEW input_received
AS
SELECT * FROM internal_input_message_received WHERE event_type != '0x2';

CREATE VIEW input_finish_acked
AS
SELECT * FROM internal_input_message_received WHERE event_type = '0x2';

CREATE VIEW input_finished
AS
SELECT * FROM internal_input_message_sent WHERE thread_name != 'InputDispatcher';

CREATE VIEW input_latency
AS
SELECT
  fa.ts - d.ts AS round_trip_dur,
  f.ts - d.ts AS finish_dur,
  r.ts - d.ts AS receive_dur,
  f.ts - r.ts AS handle_dur,
  fa.ts - f.ts AS ack_dur,
  f.tid,
  f.thread_name,
  f.pid,
  f.process_name,
  d.event_type,
  d.event_seq,
  d.event_channel,
  d.track_id,
  d.ts,
  d.dur
FROM input_dispatched d
LEFT JOIN input_received r
  ON
    REPLACE(r.event_channel, '(client)', '(server)') = d.event_channel AND d.event_seq = r.event_seq
LEFT JOIN input_finished f
  ON
    REPLACE(f.event_channel, '(client)', '(server)') = d.event_channel AND d.event_seq = f.event_seq
LEFT JOIN input_finish_acked fa
  ON fa.event_channel = d.event_channel AND d.event_seq = fa.event_seq
ORDER BY round_trip_dur DESC;
