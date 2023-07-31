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

-- Converts a tid to the last utid mapped.
--
-- @arg tid INT Thread tid.
--
-- @ret INT     Thread utid.
CREATE PERFETTO FUNCTION tid_to_utid(tid INT)
RETURNS INT AS
SELECT MAX(utid) FROM thread WHERE tid = ($tid);

-- Converts a pid to the last upid mapped.
--
-- @arg pid INT Thread pid.
--
-- @ret INT     Thread upid.
CREATE PERFETTO FUNCTION pid_to_upid(pid INT)
RETURNS INT AS
SELECT MAX(upid) FROM process WHERE pid = ($pid);
