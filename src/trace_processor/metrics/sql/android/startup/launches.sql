--
-- Copyright 2019 The Android Open Source Project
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

-- This metric will be deprecated soon. All of the tables have been 
-- migrated to SQL standard library and can be imported as
SELECT IMPORT('android.startup.launches');


DROP TABLE IF EXISTS launching_events;
CREATE TABLE launching_events AS
SELECT * FROM android_launching_events;

DROP TABLE IF EXISTS launches;
CREATE TABLE launches AS
SELECT * FROM android_launches;

DROP TABLE IF EXISTS launch_processes;
CREATE TABLE launch_processes AS
SELECT * FROM android_launch_processes;

DROP VIEW IF EXISTS launch_threads;
CREATE VIEW launch_threads AS
SELECT * FROM android_launch_threads;
