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
--

-- Statsd atoms.
--
-- A subset of the slice table containing statsd atom instant events.
--
-- @column id                        As the slice table.
-- @column type                      As the slice table.
-- @column ts                        As the slice table.
-- @column dur                       As the slice table.
-- @column arg_set_id                As the slice table.
-- @column thread_instruction_count  As the slice table.
-- @column thread_instruction_delta  As the slice table.
-- @column track_id                  As the slice table.
-- @column category                  As the slice table.
-- @column name                      As the slice table.
-- @column depth                     As the slice table.
-- @column stack_id                  As the slice table.
-- @column parent_stack_id           As the slice table.
-- @column parent_id                 As the slice table.
-- @column thread_ts                 As the slice table.
-- @column thread_dur                As the slice table.
CREATE VIEW android_statsd_atoms AS
SELECT
 *
FROM slice
JOIN track ON slice.track_id = track.id
WHERE
  track.name = 'Statsd Atoms';


