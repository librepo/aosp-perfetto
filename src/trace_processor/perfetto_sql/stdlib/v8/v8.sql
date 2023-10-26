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

SELECT CREATE_VIEW_FUNCTION(
  'WALK_STACK(callsite_id INT)',
  'id INT, type STRING, depth INT, parent_id INT, frame_id INT',
  'WITH
     R AS (
       SELECT
         id,
         type,
         depth,
         parent_id,
         frame_id
       FROM STACK_PROFILE_CALLSITE
       WHERE id = $callsite_id
       UNION ALL
       SELECT
         parent.id,
         parent.type,
         parent.depth,
         parent.parent_id,
         parent.frame_id
       FROM
         R AS child, STACK_PROFILE_CALLSITE AS parent
       ON (child.parent_id = parent.id)
     )
   SELECT *
   FROM R'
);