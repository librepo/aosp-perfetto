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

-- Events when CPU entered hypervisor.
--
-- @column cpu						CPU that entered hypervisor.
-- @column ts             Timestamp when CPU entered hypervisor (in microseconds).
-- @column dur            How much time CPU spent in hypervisor (in microseconds).
-- @column reason         Reason for entering hypervisor, or NULL if unknown.
-- @column arg_set_id     The arg_set_id column from slices table, can be used to extract additional metadata via EXTRACT_ARG.
CREATE VIEW pkvm_hypervisor_events AS
SELECT
  cpu_track.cpu as cpu,
  slice.ts as ts,
  slice.dur as dur,
  EXTRACT_ARG(slice.arg_set_id, 'hyp_enter_reason') as reason,
  slice.arg_set_id as arg_set_id
FROM slice
JOIN cpu_track ON cpu_track.id = slice.track_id
WHERE
  slice.category = 'pkvm_hyp'
