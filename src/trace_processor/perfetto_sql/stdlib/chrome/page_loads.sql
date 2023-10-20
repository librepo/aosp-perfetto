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

-- TODO(b/306300843): The recorded navigation ids are not guaranteed to be
-- unique within a trace; they are only guaranteed to be unique within a single
-- chrome instance. Chrome instance id needs to be recorded, and used here in
-- combination with navigation id to uniquely identify page load metrics.

INCLUDE PERFETTO MODULE common.slices;

-- All PageLoad-related events and the associated data. Currently these events
-- include NavigationToFirstContentfulPaint and
-- NavigationToLargestContentfulPaint, and record Navigation ID and URL.
--
-- For more information on FirstContentfulPaint: https://web.dev/articles/fcp.
-- For more information on LargestContentfulPaint: https://web.dev/articles/lcp.
--
-- @column navigation_id             ID of the navigation associated with the
--                                   page load event.
-- @column navigation_start          Timestamp of the start of navigation.
-- @column fcp                       Duration until the first contentful paint.
-- @column fcp_ts                    Timestamp of the first contentful paint.
-- @column lcp                       Duration until the largest contentful
--                                   paint.
-- @column lcp_ts                    Timestamp of the largest contentful paint.
-- @column url                       URL at the page load event.
-- @column browser_upid              The unique process id (upid) of the browser
--                                   process where the page load occurred.
CREATE PERFETTO TABLE chrome_page_loads AS
WITH fcp AS (
  SELECT
    ts,
    dur,
    EXTRACT_ARG(arg_set_id, 'page_load.navigation_id') AS navigation_id,
    EXTRACT_ARG(arg_set_id, 'page_load.url') AS url,
    upid AS browser_upid
  FROM process_slice
  WHERE name = 'PageLoadMetrics.NavigationToFirstContentfulPaint'
),
lcp AS (
  SELECT
    ts,
    dur,
    EXTRACT_ARG(arg_set_id, 'page_load.navigation_id')
      AS navigation_id
  FROM slice
  WHERE  name = 'PageLoadMetrics.NavigationToLargestContentfulPaint'
)
SELECT
 fcp.navigation_id,
 fcp.ts AS navigation_start,
 fcp.dur AS fcp,
 fcp.ts + fcp.dur AS fcp_ts,
 lcp.dur AS lcp,
 IFNULL(lcp.dur, 0) + IFNULL(lcp.ts, 0) AS lcp_ts,
 fcp.url,
 fcp.browser_upid
FROM fcp
  LEFT JOIN lcp USING(navigation_id);

-- TODO(b/306300843) - a unique id can only be generated once chrome instance
-- ids are recorded. For now, return only the navigation id.
--
-- Generates a unique navigation id.
--
-- @arg navigation_id INT   Name of slice
-- @ret INT                 Unique navigation id
CREATE PERFETTO FUNCTION chrome_get_uniqe_navigation_id(navigation_id INT)
RETURNS INT AS
SELECT $navigation_id;
