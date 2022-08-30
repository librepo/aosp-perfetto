--
-- Copyright 2020 The Android Open Source Project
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
-- Creates metric with info about breakdowns and jank for GestureScrollBegin and GestureScrollUpdate.

SELECT RUN_METRIC('chrome/scroll_jank.sql');

-- Creates view about Scroll InputLatency event. It contains info about event's type and jank.
DROP VIEW IF EXISTS scroll_jank_with_type;
CREATE VIEW scroll_jank_with_type
AS
SELECT
  scroll_jank.slice_id as slice_id,
  scroll_jank.ts as ts,
  scroll_jank.jank as jank,
  scroll_jank.prev_jank as prev_jank,
  scroll_jank.next_jank as next_jank,
  CASE 
     WHEN slice.name = "InputLatency::GestureScrollBegin" THEN "GESTURE_SCROLL_BEGIN"
     WHEN slice.name = "InputLatency::GestureScrollUpdate" THEN "GESTURE_SCROLL_UPDATE"
  END as event_type
FROM scroll_jank INNER JOIN slice
ON scroll_jank.slice_id = slice.slice_id;
  
-- Select scroll EventLatency events.
DROP VIEW IF EXISTS scroll_event_latency;
CREATE VIEW scroll_event_latency
AS
SELECT 
  *,
 EXTRACT_ARG(arg_set_id, "event_latency.event_type") as event_type
FROM slice
WHERE 
  name = "EventLatency" AND 
  event_type in ("GESTURE_SCROLL_BEGIN", "GESTURE_SCROLL_UPDATE", "INERTIAL_GESTURE_SCROLL_UPDATE", "FIRST_GESTURE_SCROLL_UPDATE");

-- Select breakdowns related to EventLatencies from `scroll_event_latency` table.
DROP VIEW IF EXISTS breakdowns;
CREATE VIEW breakdowns
AS
SELECT 
  slice.name as slice_name,
  slice.dur as slice_dur,
  scroll_event_latency.slice_id as event_latency_id,
  scroll_event_latency.ts as event_latency_ts,
  scroll_event_latency.dur as event_latency_dur,
  scroll_event_latency.event_type as event_type
FROM slice INNER JOIN scroll_event_latency ON slice.parent_id = scroll_event_latency.slice_id;
  
-- Creates view where each row is an info about one EvenetLatency event. Columns are duration of breakdwons.
DROP VIEW IF EXISTS breakdowns_per_event_latency;
CREATE VIEW breakdowns_per_event_latency
AS
SELECT
  event_latency_id,
  event_latency_ts,
  event_latency_dur,
  event_type,
  max(CASE WHEN slice_name = "GenerationToBrowserMain" THEN slice_dur end) GenerationToBrowserMain_ms,
  max(CASE WHEN slice_name = "BrowserMainToRendererCompositor" THEN slice_dur end) BrowserMainToRendererCompositor_ms,
  max(CASE WHEN slice_name = "RendererCompositorQueueingDelay" THEN slice_dur end) RendererCompositorQueueingDelay_ms,
  max(CASE WHEN slice_name = "RendererCompositorProcessing" THEN slice_dur end) RendererCompositorProcessing_ms,
  max(CASE WHEN slice_name = "RendererCompositorToMain" THEN slice_dur end) RendererCompositorToMain_ms,
  max(CASE WHEN slice_name = "RendererMainProcessing" THEN slice_dur end) RendererMainProcessing_ms,

  max(CASE WHEN slice_name = "ArrivedInRendererCompositorToTermination" THEN slice_dur end) ArrivedInRendererCompositorToTermination_ms,
  max(CASE WHEN slice_name = "RendererCompositorStartedToTermination" THEN slice_dur end) RendererCompositorStartedToTermination_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToTermination" THEN slice_dur end) RendererCompositorFinishedToTermination_ms,
  max(CASE WHEN slice_name = "RendererMainStartedToTermination" THEN slice_dur end) RendererMainStartedToTermination_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToTermination" THEN slice_dur end) RendererMainFinishedToTermination_ms,

  max(CASE WHEN slice_name = "BeginImplFrameToSendBeginMainFrame" THEN slice_dur end) BeginImplFrameToSendBeginMainFrame_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToSendBeginMainFrame" THEN slice_dur end) RendererCompositorFinishedToSendBeginMainFrame_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToBeginImplFrame" THEN slice_dur end) RendererCompositorFinishedToBeginImplFrame_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToCommit" THEN slice_dur end) RendererCompositorFinishedToCommit_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToEndCommit" THEN slice_dur end) RendererCompositorFinishedToEndCommit_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToActivation" THEN slice_dur end) RendererCompositorFinishedToActivation_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToEndActivate" THEN slice_dur end) RendererCompositorFinishedToEndActivate_ms,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToSubmitCompositorFrame" THEN slice_dur end) RendererCompositorFinishedToSubmitCompositorFrame_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToBeginImplFrame" THEN slice_dur end) RendererMainFinishedToBeginImplFrame_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToSendBeginMainFrame" THEN slice_dur end) RendererMainFinishedToSendBeginMainFrame_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToCommit" THEN slice_dur end) RendererMainFinishedToCommit_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToEndCommit" THEN slice_dur end) RendererMainFinishedToEndCommit_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToActivation" THEN slice_dur end) RendererMainFinishedToActivation_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToEndActivate" THEN slice_dur end) RendererMainFinishedToEndActivate_ms,
  max(CASE WHEN slice_name = "RendererMainFinishedToSubmitCompositorFrame" THEN slice_dur end) RendererMainFinishedToSubmitCompositorFrame_ms,

  max(CASE WHEN slice_name = "EndActivateToSubmitCompositorFrame" THEN slice_dur end) EndActivateToSubmitCompositorFrame_ms,
  max(CASE WHEN slice_name = "SubmitCompositorFrameToPresentationCompositorFrame" THEN slice_dur end) SubmitCompositorFrameToPresentationCompositorFrame_ms,
  max(CASE WHEN slice_name = "SendBeginMainFrameToCommit" THEN slice_dur end) SendBeginMainFrameToCommit_ms,
  max(CASE WHEN slice_name = "Commit" THEN slice_dur end) Commit_ms,
  max(CASE WHEN slice_name = "EndCommitToActivation" THEN slice_dur end) EndCommitToActivation_ms,
  max(CASE WHEN slice_name = "Activation" THEN slice_dur end) Activation_ms,
-- This column indicates whether there are unknown breakdowns.
-- Contains: NULL if there are unknown breakdowns, otherwise a list of unknown breakdows.
  group_concat(CASE 
    WHEN slice_name not in ("GenerationToBrowserMain", "GenerationToRendererCompositor", "BrowserMainToRendererCompositor", "RendererCompositorQueueingDelay", "RendererCompositorToMain", "RendererCompositorProcessing", "RendererMainProcessing", "EndActivateToSubmitCompositorFrame", "SubmitCompositorFrameToPresentationCompositorFrame", "ArrivedInRendererCompositorToTermination",  "RendererCompositorStartedToTermination", "RendererMainFinishedToTermination", "RendererCompositorFinishedToTermination", "RendererMainStartedToTermination", "RendererCompositorFinishedToBeginImplFrame", "RendererCompositorFinishedToCommit", "RendererCompositorFinishedToEndCommit", "RendererCompositorFinishedToActivation", "RendererCompositorFinishedToEndActivate",  "RendererCompositorFinishedToSubmitCompositorFrame", "RendererMainFinishedToBeginImplFrame", "RendererMainFinishedToSendBeginMainFrame", "RendererMainFinishedToCommit", "RendererMainFinishedToEndCommit", "RendererMainFinishedToActivation", "RendererMainFinishedToEndActivate", "RendererMainFinishedToSubmitCompositorFrame", "BeginImplFrameToSendBeginMainFrame", "RendererCompositorFinishedToSendBeginMainFrame", "SendBeginMainFrameToCommit", "Commit", "EndCommitToActivation", "Activation") THEN slice_name
  END) unknown_columns_error
FROM breakdowns
GROUP BY event_latency_id;

-- Add info about jank to EventLatency events from `breakdowns_per_event_latency` table.
-- In result it will be something like this:
-- | jank | prev_jank | next_jank | event_latency_id | GenerationToBrowserMain_ms | BrowserMainToRendererCompositor_ms |...|
-- |------|-----------|-----------|------------------|----------------------------|------------------------------------|---
-- | 1    | 1         | 0         | 1234567          | 30                         | 50                                 |   |
DROP VIEW IF EXISTS event_latency_with_breakdowns;
CREATE VIEW event_latency_with_breakdowns
AS
SELECT 
  scroll_jank_with_type.jank,
  scroll_jank_with_type.next_jank,
  scroll_jank_with_type.prev_jank,
  breakdowns_per_event_latency.*
FROM breakdowns_per_event_latency INNER JOIN scroll_jank_with_type
ON breakdowns_per_event_latency.event_latency_ts = scroll_jank_with_type.ts AND 
CASE
  WHEN breakdowns_per_event_latency.event_type in ("INERTIAL_GESTURE_SCROLL_UPDATE", "FIRST_GESTURE_SCROLL_UPDATE") then scroll_jank_with_type.event_type = "GESTURE_SCROLL_UPDATE"
  ELSE breakdowns_per_event_latency.event_type = scroll_jank_with_type.event_type
END;
