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

-- Computes a pprof profile FROM Trace Processor metatrace slices.

SELECT IMPORT('common.slices');

-- This function computes an appropriate representation (as a set of stack frames)
-- for a given slice, based on its name and appropriate arguments.
-- @arg id INT  Slice ID.
-- @ret BYTES   Serialized stack frames.
SELECT CREATE_FUNCTION('internal_metatrace_get_stack_frames_for_slice(id INT)', 'BYTES',
'
  SELECT
    (CASE name
      WHEN "CREATE_VIEW_FUNCTION" then cat_stacks(name, extract_arg(arg_set_id, "Function"))
      WHEN "SQL_FUNCTION_CALL" then cat_stacks(name, extract_arg(arg_set_id, "Function"))
      WHEN "DB_TABLE_FILTER_AND_SORT" then cat_stacks(name, extract_arg(arg_set_id, "Table"))
      WHEN "DYNAMIC_TABLE_GENERATE" then cat_stacks(name, extract_arg(arg_set_id, "Table"))
      ELSE cat_stacks(name)
    END)
  FROM slice
  WHERE id = $id
');
SELECT EXPERIMENTAL_MEMOIZE('internal_metatrace_get_stack_frames_for_slice');

-- This function computes an appropriate representation (as a set of stack frames)
-- for a given slice and its parents.
-- @arg id INT  Slice ID.
-- @ret BYTES   Serialized stack frames.
SELECT CREATE_FUNCTION('internal_metatrace_get_stack_for_slice(id INT)', 'BYTES',
'
  SELECT
    IIF(parent_id is not null,
      CAT_STACKS(
        internal_metatrace_get_stack_for_slice(parent_id),
        internal_metatrace_get_stack_frames_for_slice($id)),
      internal_metatrace_get_stack_frames_for_slice($id)
    )
  FROM slice
  WHERE slice.id = $id
');
SELECT EXPERIMENTAL_MEMOIZE('internal_metatrace_get_stack_for_slice');

-- Return a pprof profile for this metatrace.
-- @ret BYTES  Serialized pprof profile.
SELECT CREATE_FUNCTION('METATRACE_TP_PROFILE()', 'BYTES',
'
SELECT
  EXPERIMENTAL_PROFILE(
    internal_metatrace_get_stack_for_slice(id),
    "duration",
    "ns",
    slice_self_dur(id)
  ) as metatrace_pprof
FROM slice
');
