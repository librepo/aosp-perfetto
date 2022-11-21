--
-- Copyright 2022 The Android Open Source Project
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

-- Creates a table view with a list of class names with a specific key
-- from the "args" table per |package_name| & |version_code|.
-- |package_name| and |version_code| can be NULL.


DROP VIEW IF EXISTS args_with_track_id;
CREATE VIEW args_with_track_id
AS
SELECT
  args.*,
  slice.track_id as track_id
FROM slice JOIN args
ON slice.arg_set_id = args.arg_set_id
WHERE args.flat_key = 'android_view_dump.activity.view.class_name';

DROP VIEW IF EXISTS args_with_utid;
CREATE VIEW args_with_utid
AS
SELECT
  args_with_track_id.*,
  thread_track.utid as utid
FROM args_with_track_id JOIN thread_track
ON args_with_track_id.track_id = thread_track.id;

DROP VIEW IF EXISTS args_with_upid;
CREATE VIEW args_with_upid
AS
SELECT
  args_with_utid.*,
  thread.upid as upid
FROM args_with_utid JOIN thread
ON args_with_utid.utid = thread.utid;

DROP VIEW IF EXISTS args_with_uid;
CREATE VIEW args_with_uid
AS
SELECT
  args_with_upid.*,
  process.uid as uid
FROM args_with_upid JOIN process
ON args_with_upid.upid = process.upid;

DROP VIEW IF EXISTS args_with_package;
CREATE VIEW args_with_package
AS
SELECT
  args_with_uid.*,
  package_list.package_name as package_name,
  package_list.version_code as version_code
FROM args_with_uid LEFT JOIN package_list
ON args_with_uid.uid = package_list.uid;

DROP VIEW IF EXISTS chrome_args_class_names_per_version;
CREATE VIEW chrome_args_class_names_per_version AS
WITH class_info AS (
  SELECT
    package_name,
    version_code,
    RepeatedField(string_value) class_names
  FROM args_with_package
  GROUP BY package_name, version_code
)
SELECT
ChromeArgsClassNames_ChromeArgsClassNamesPerVersion(
  'package_name', package_name,
  'version_code', version_code,
  'class_name', class_names
) class_names_per_version
FROM class_info;

DROP VIEW IF EXISTS chrome_args_class_names_output;
CREATE VIEW chrome_args_class_names_output
AS
SELECT
ChromeArgsClassNames(
  'class_names_per_version', RepeatedField(class_names_per_version)
)
FROM chrome_args_class_names_per_version;
