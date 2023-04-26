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

DROP VIEW IF EXISTS chrome_top_level_scrolls_latency_info;

-- Defines slices for all of the individual scrolls in a trace based on the
-- LatencyInfo-based scroll definition.
--
-- @column id            Row number (unique id) for the scroll, used in trace
--                       processing.
-- @column scroll_id     The unique identifier unifying all events in a given
--                       scroll.
-- @column ts            The start timestamp of the scroll.
-- @column dur           The duration of the scroll.
--
-- NOTE: this view of top level scrolls is based on the LatencyInfo definition
-- of a scroll, which differs subtly from the defintion based on EventLatencies.
-- TODO(b/225885015): add support for EventLatency based definition.
CREATE VIEW chrome_top_level_scrolls_latency_info AS
  SELECT
    row_number() over () AS id,
    extract_arg(arg_set_id, 'chrome_latency_info.gesture_scroll_id') AS scroll_id,
    MIN(ts) AS ts,
    CAST(MAX(ts + dur) - MIN(ts) AS INT) AS dur
  FROM slice
  WHERE extract_arg(arg_set_id, 'chrome_latency_info.gesture_scroll_id') IS NOT NULL
  GROUP BY scroll_id;