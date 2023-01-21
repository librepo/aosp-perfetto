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

-- Artificial table of values from range 1 to provided number.
-- @arg to INT  Integer of maximal value in range.
-- @column num  Column of numbers from 1 to {to}.
SELECT CREATE_VIEW_FUNCTION(
    'NUMBER_GENERATOR(to INT)',
    'num INT',
    'WITH NUMS AS
        (SELECT 1 num UNION SELECT num + 1
        from NUMS
        WHERE num < $to)
    SELECT num FROM NUMS;'
);