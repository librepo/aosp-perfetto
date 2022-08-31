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
-- Creates metric with info about breakdowns and jank for GestureScrollBegin and GestureScrollUpdate.

-- Select EventLatency events.
DROP VIEW IF EXISTS event_latency;
CREATE VIEW event_latency
AS
SELECT
  *,
 EXTRACT_ARG(arg_set_id, "event_latency.event_type") as event_type
FROM slice
WHERE
  name = "EventLatency";

-- Select breakdowns related to EventLatencies from `event_latency` table.
DROP VIEW IF EXISTS breakdowns;
CREATE VIEW breakdowns
AS
SELECT
  slice.name as slice_name,
  slice.dur as slice_dur,
  event_latency.slice_id as event_latency_id,
  event_latency.ts as event_latency_ts,
  event_latency.dur as event_latency_dur,
  event_latency.event_type as event_type
FROM slice INNER JOIN event_latency
ON slice.parent_id = event_latency.slice_id;

-- Creates view where each row is an info about one EvenetLatency event. Columns are duration of breakdwons.
-- In result it will be something like this:
-- | event_latency_id | event_latency_ts | event_latency_dur | event_type       | GenerationToBrowserMain_ns | BrowserMainToRendererCompositor_ns |...|
-- |------------------|------------------|-------------------|------------------|----------------------------|------------------------------------|---|
-- | 123              | 1661947470       | 20                | 1234567          | 30                         | 50                                 |   |
DROP VIEW IF EXISTS event_lantency_to_breakdowns;
CREATE VIEW event_lantency_to_breakdowns
AS
SELECT
  event_latency_id,
  event_latency_ts,
  event_latency_dur,
  event_type,
  max(CASE WHEN slice_name = "GenerationToRendererCompositor" THEN slice_dur end) GenerationToRendererCompositor_ns,
  max(CASE WHEN slice_name = "GenerationToBrowserMain" THEN slice_dur end) GenerationToBrowserMain_ns,
  max(CASE WHEN slice_name = "BrowserMainToRendererCompositor" THEN slice_dur end) BrowserMainToRendererCompositor_ns,
  max(CASE WHEN slice_name = "RendererCompositorQueueingDelay" THEN slice_dur end) RendererCompositorQueueingDelay_ns,
  max(CASE WHEN slice_name = "RendererCompositorProcessing" THEN slice_dur end) RendererCompositorProcessing_ns,
  max(CASE WHEN slice_name = "RendererCompositorToMain" THEN slice_dur end) RendererCompositorToMain_ns,
  max(CASE WHEN slice_name = "RendererMainProcessing" THEN slice_dur end) RendererMainProcessing_ns,

  max(CASE WHEN slice_name = "ArrivedInRendererCompositorToTermination" THEN slice_dur end) ArrivedInRendererCompositorToTermination_ns,
  max(CASE WHEN slice_name = "RendererCompositorStartedToTermination" THEN slice_dur end) RendererCompositorStartedToTermination_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToTermination" THEN slice_dur end) RendererCompositorFinishedToTermination_ns,
  max(CASE WHEN slice_name = "RendererMainStartedToTermination" THEN slice_dur end) RendererMainStartedToTermination_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToTermination" THEN slice_dur end) RendererMainFinishedToTermination_ns,

  max(CASE WHEN slice_name = "BeginImplFrameToSendBeginMainFrame" THEN slice_dur end) BeginImplFrameToSendBeginMainFrame_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToSendBeginMainFrame" THEN slice_dur end) RendererCompositorFinishedToSendBeginMainFrame_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToBeginImplFrame" THEN slice_dur end) RendererCompositorFinishedToBeginImplFrame_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToCommit" THEN slice_dur end) RendererCompositorFinishedToCommit_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToEndCommit" THEN slice_dur end) RendererCompositorFinishedToEndCommit_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToActivation" THEN slice_dur end) RendererCompositorFinishedToActivation_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToEndActivate" THEN slice_dur end) RendererCompositorFinishedToEndActivate_ns,
  max(CASE WHEN slice_name = "RendererCompositorFinishedToSubmitCompositorFrame" THEN slice_dur end) RendererCompositorFinishedToSubmitCompositorFrame_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToBeginImplFrame" THEN slice_dur end) RendererMainFinishedToBeginImplFrame_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToSendBeginMainFrame" THEN slice_dur end) RendererMainFinishedToSendBeginMainFrame_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToCommit" THEN slice_dur end) RendererMainFinishedToCommit_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToEndCommit" THEN slice_dur end) RendererMainFinishedToEndCommit_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToActivation" THEN slice_dur end) RendererMainFinishedToActivation_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToEndActivate" THEN slice_dur end) RendererMainFinishedToEndActivate_ns,
  max(CASE WHEN slice_name = "RendererMainFinishedToSubmitCompositorFrame" THEN slice_dur end) RendererMainFinishedToSubmitCompositorFrame_ns,

  max(CASE WHEN slice_name = "EndActivateToSubmitCompositorFrame" THEN slice_dur end) EndActivateToSubmitCompositorFrame_ns,
  max(CASE WHEN slice_name = "SubmitCompositorFrameToPresentationCompositorFrame" THEN slice_dur end) SubmitCompositorFrameToPresentationCompositorFrame_ns,
  max(CASE WHEN slice_name = "SendBeginMainFrameToCommit" THEN slice_dur end) SendBeginMainFrameToCommit_ns,
  max(CASE WHEN slice_name = "Commit" THEN slice_dur end) Commit_ns,
  max(CASE WHEN slice_name = "EndCommitToActivation" THEN slice_dur end) EndCommitToActivation_ns,
  max(CASE WHEN slice_name = "Activation" THEN slice_dur end) Activation_ns,
-- This column indicates whether there are unknown breakdowns.
-- Contains: NULL if there are no unknown breakdowns, otherwise a list of unknown breakdows.
  group_concat(CASE
    WHEN slice_name not in ("GenerationToBrowserMain", "GenerationToRendererCompositor", "BrowserMainToRendererCompositor", "RendererCompositorQueueingDelay", "RendererCompositorToMain", "RendererCompositorProcessing", "RendererMainProcessing", "EndActivateToSubmitCompositorFrame", "SubmitCompositorFrameToPresentationCompositorFrame", "ArrivedInRendererCompositorToTermination",  "RendererCompositorStartedToTermination", "RendererMainFinishedToTermination", "RendererCompositorFinishedToTermination", "RendererMainStartedToTermination", "RendererCompositorFinishedToBeginImplFrame", "RendererCompositorFinishedToCommit", "RendererCompositorFinishedToEndCommit", "RendererCompositorFinishedToActivation", "RendererCompositorFinishedToEndActivate",  "RendererCompositorFinishedToSubmitCompositorFrame", "RendererMainFinishedToBeginImplFrame", "RendererMainFinishedToSendBeginMainFrame", "RendererMainFinishedToCommit", "RendererMainFinishedToEndCommit", "RendererMainFinishedToActivation", "RendererMainFinishedToEndActivate", "RendererMainFinishedToSubmitCompositorFrame", "BeginImplFrameToSendBeginMainFrame", "RendererCompositorFinishedToSendBeginMainFrame", "SendBeginMainFrameToCommit", "Commit", "EndCommitToActivation", "Activation") THEN slice_name
  END) unknown_columns_error
FROM breakdowns
GROUP BY event_latency_id;
