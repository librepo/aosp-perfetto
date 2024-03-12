--
-- Copyright 2024 The Android Open Source Project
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

-- Returns bigger value out of two passed.
CREATE PERFETTO FUNCTION MAX_VAL(
    -- First value.
    A INT,
    -- Second value.
    B INT
) RETURNS
-- Bigger argument.
INT AS
SELECT IIF($A > $B, $A, $B);

-- Returns smaller value out of two passed.
CREATE PERFETTO FUNCTION MIN_VAL(
    -- First value.
    A INT,
    -- Second value.
    B INT
) RETURNS
-- Smaller argument.
INT
AS
SELECT IIF($A < $B, $A, $B);