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

-- This file specifies common metrics/tables for critical user interactions. It
-- is expected to be in flux as metrics are added across different CUI types.
-- Currently we only track Chrome page loads and their associated metrics.

INCLUDE PERFETTO MODULE chrome.page_loads;

-- All critical user interaction events, including type and table with
-- associated metrics.
--
-- @column id                        Unique identifier of the interaction.
-- @column name                      Interaction name - e.g. 'PageLoad', 'Tap',
--                                   etc. Interactions will have unique metrics
--                                   stored in other tables.
-- @column ts                        Timestamp of the CUI event.
-- @column dur                       Duration of the CUI event.
-- @column table_bane                The SQL table where metrics for this
--                                   interaction can be found - for example,
--                                   chrome_page_loads for .
CREATE PERFETTO TABLE chrome_critical_user_interactions AS
SELECT
  chrome_get_uniqe_navigation_id(navigation_id) AS id,
  'PageLoad' AS name,
  navigation_start AS ts,
  IFNULL(lcp, fcp) AS dur,
  'chrome_page_loads' AS table_name
FROM chrome_page_loads;
