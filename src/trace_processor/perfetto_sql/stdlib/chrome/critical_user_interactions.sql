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
-- Currently we only track the PageLoad related events
-- NavigationToFirstContentfulPaint and NavigationToLargestContentfulPaint.

-- All PageLoad-related events and the associated data. Currently these events
-- include NavigationToFirstContentfulPaint and
-- NavigationToLargestContentfulPaint, and record Navigation ID and URL.
-- @column navigation_id             ID of the navigation associated with the
--                                   page load event.
-- @column navigation_start          Timestamp of the start of navigation.
-- @column fcp_duration              Duration of the first contentful paint.
-- @column lcp_duration              Duration of the largest contentful paint.
-- @column url                       URL at the page load event.
CREATE VIEW chrome_page_loads AS
WITH fcp AS (
  SELECT
    ts,
    dur,
    EXTRACT_ARG(arg_set_id, 'debug.page_load_metrics.navigation_id') AS navigation_id,
    EXTRACT_ARG(arg_set_id, 'debug.page_load_metrics.url') AS url
  FROM slice
  WHERE name = 'PageLoadMetrics.NavigationToFirstContentfulPaint'
),
lcp AS (
  SELECT
    ts,
    dur,
    EXTRACT_ARG(arg_set_id, 'debug.page_load_metrics.navigation_id') AS navigation_id
  FROM slice
  WHERE  name = 'PageLoadMetrics.NavigationToLargestContentfulPaint'
)
SELECT
 fcp.navigation_id,
 fcp.ts AS navigation_start,
 fcp.dur AS fcp_duration,
 lcp.dur AS lcp_duration,
 fcp.url
FROM fcp
  LEFT JOIN lcp USING(navigation_id);

-- All critical user interaction events, including type.
--
-- @column id                        Unique identifier of the interaction.
-- @column name                      Interaction name.
-- @column ts                        Timestamp of the CUI event.
-- @column dur                       Duration of the CUI event.
-- @column type                      The type of CUI event (e.g. PageLoad, Tap,
--                                   more TBD).
CREATE PERFETTO TABLE chrome_critical_user_interactions AS
SELECT
  navigation_id AS id,
  'Navigation' AS name,
  navigation_start AS ts,
  MAX(IFNULL(fcp_duration, 0), IFNULL(lcp_duration, 0)) AS dur,
  'PageLoad' AS type
FROM chrome_page_loads;
