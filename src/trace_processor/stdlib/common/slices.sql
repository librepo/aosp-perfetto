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

--
-- Thread slices view functions
--

CREATE VIEW internal_thread_slices_detailed AS
SELECT
  slice.id AS slice_id,
  slice.name AS slice_name,
  ts,
  dur,
  slice.depth AS slice_depth,
  slice.arg_set_id,
  utid,
  thread.name AS thread_name,
  upid,
  process.name AS process_name
FROM slice
JOIN thread_track ON slice.track_id = thread_track.id
JOIN thread using (utid)
LEFT JOIN process using (upid);

-- Detailed thread slices data with process and thread for thread with provided utid.
--
-- @arg utid INT          Utid of thread.
-- @column slice_id       Id of slice.
-- @column slice_name     Name of slice
-- @column ts             Timestamp of slice start.
-- @column dur            Duration of slice.
-- @column slice_depth    Depth of slice
-- @column arg_set_id     Slice arg set id.
-- @column utid           Utid of thread with slice.
-- @column thread_name    Name of thread with slice.
-- @column upid           Upid of process with slice.
-- @column process_name   Name of process with slice.
SELECT CREATE_VIEW_FUNCTION(
'THREAD_SLICES_FOR_UTID(utid INT)',
  '
    slice_id INT,
    slice_name STRING,
    ts LONG,
    dur LONG,
    slice_depth INT,
    arg_set_id INT,
    utid INT,
    thread_name STRING,
    upid INT,
    process_name STRING
  ',
'
  SELECT * FROM internal_thread_slices_detailed
  WHERE utid = $utid;
');

-- Detailed thread slices data with process and thread for process with provided upid.
--
-- @arg upid INT          Upid of process
-- @column slice_id       Id of slice.
-- @column slice_name     Name of slice
-- @column ts             Timestamp of slice start.
-- @column dur            Duration of slice.
-- @column slice_depth    Depth of slice
-- @column arg_set_id     Slice arg set id.
-- @column utid           Utid of thread with slice.
-- @column thread_name    Name of thread with slice.
-- @column upid           Upid of process with slice.
-- @column process_name   Name of process with slice.
SELECT CREATE_VIEW_FUNCTION(
  'THREAD_SLICES_FOR_UPID(upid INT)',
  '
    slice_id INT,
    slice_name STRING,
    ts LONG,
    dur LONG,
    slice_depth INT,
    arg_set_id INT,
    utid INT,
    thread_name STRING,
    upid INT,
    process_name STRING
  ',
  '
    SELECT * FROM internal_thread_slices_detailed
    WHERE upid = $upid;
  '
);


-- Detailed thread slices data with process and thread for specified object name.
--
-- Searches for name with GLOB for specified object (process, thread or slice).
--
-- @arg name_of STRING    One of: process, thread or slice.
-- @arg glob_name STRING  Name to search for.
-- @column slice_id       Id of slice.
-- @column slice_name     Name of slice
-- @column ts             Timestamp of slice start.
-- @column dur            Duration of slice.
-- @column slice_depth    Depth of slice
-- @column arg_set_id     Slice arg set id.
-- @column utid           Utid of thread with slice.
-- @column thread_name    Name of thread with slice.
-- @column upid           Upid of process with slice.
-- @column process_name   Name of process with slice.
SELECT CREATE_VIEW_FUNCTION(
  'THREAD_SLICES_FOR_GLOB_NAME(name_of STRING, glob_name STRING)',
  '
    slice_id INT,
    slice_name STRING,
    ts LONG,
    dur LONG,
    slice_depth INT,
    arg_set_id INT,
    utid INT,
    thread_name STRING,
    upid INT,
    process_name STRING
  ',
  '
    SELECT * FROM internal_thread_slices_detailed
    WHERE
        CASE $name_of
            WHEN "slice" THEN slice_name
            WHEN "thread" THEN thread_name
            WHEN "process" THEN process_name
        END
    GLOB $glob_name;
  ');

--
-- Process slices view functions
--


CREATE VIEW internal_process_slices_detailed AS
SELECT
  slice.id AS slice_id,
  slice.name AS slice_name,
  ts,
  dur,
  slice.depth AS slice_depth,
  slice.arg_set_id,
  upid,
  process.name AS process_name
FROM slice
JOIN process_track ON slice.track_id = process_track.id
JOIN process using (upid);

-- Detailed process slices data for process with provided upid.
--
-- @arg upid INT          Upid of process
-- @column slice_id       Id of slice.
-- @column slice_name     Name of slice
-- @column ts             Timestamp of slice start.
-- @column dur            Duration of slice.
-- @column slice_depth    Depth of slice
-- @column arg_set_id     Slice arg set id.
-- @column upid           Upid of process with slice.
-- @column process_name   Name of process with slice.
SELECT CREATE_VIEW_FUNCTION(
  'PROCESS_SLICES_FOR_UPID(upid INT)',
  '
    slice_id INT,
    slice_name STRING,
    ts LONG,
    dur LONG,
    slice_depth INT,
    arg_set_id INT,
    upid INT,
    process_name STRING
  ',
  '
    SELECT * FROM internal_process_slices_detailed
    WHERE upid = $upid;
  '
);


-- Detailed process slices data for specified object name.
--
-- Searches for name with GLOB for process or slice.
--
-- @arg name_of STRING    Process or slice.
-- @arg glob_name STRING  Name to search for.
-- @column slice_id       Id of slice.
-- @column slice_name     Name of slice
-- @column ts             Timestamp of slice start.
-- @column dur            Duration of slice.
-- @column slice_depth    Depth of slice
-- @column arg_set_id     Slice arg set id.
-- @column upid           Upid of process with slice.
-- @column process_name   Name of process with slice.
SELECT CREATE_VIEW_FUNCTION(
  'PROCESS_SLICES_FOR_GLOB_NAME(name_of STRING, glob_name STRING)',
  '
    slice_id INT,
    slice_name STRING,
    ts LONG,
    dur LONG,
    slice_depth INT,
    arg_set_id INT,
    upid INT,
    process_name STRING
  ',
  '
    SELECT * FROM internal_process_slices_detailed
    WHERE
        CASE $name_of
            WHEN "slice" THEN slice_name
            WHEN "process" THEN process_name
        END
    GLOB $glob_name;
  '
);


-- Checks if slice has an ancestor with provided name.
--
-- @arg id INT              Id of the slice to check parents of.
-- @arg parent_name STRING  Name of potential ancestor slice.
-- @ret BOOL                Whether `parent_name` is a name of an ancestor slice.
SELECT
  CREATE_FUNCTION(
    'HAS_PARENT_SLICE_WITH_NAME(id INT, parent_name STRING)',
    'BOOL',
    '
    SELECT EXISTS(
      SELECT 1
      FROM ancestor_slice($id)
      WHERE name = $parent_name
      LIMIT 1
    );
  '
);

-- Count slices with specified name.
--
-- @arg slice_glob STRING Name of the slices to counted.
-- @ret INT               Number of slices with the name.
SELECT CREATE_FUNCTION(
  'SLICE_COUNT(slice_glob STRING)',
  'INT',
  'SELECT COUNT(1) FROM slice WHERE name GLOB $slice_glob;'
);
