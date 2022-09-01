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
DROP VIEW IF EXISTS event_latency_breakdowns;
CREATE VIEW event_latency_breakdowns
AS
SELECT
  slice.id as slice_id,
  slice.name as name,
  slice.dur as dur,
  event_latency.slice_id as event_latency_id,
  event_latency.track_id as event_latency_track_id,
  event_latency.ts as event_latency_ts,
  event_latency.dur as event_latency_dur,
  event_latency.event_type as event_type
FROM slice INNER JOIN event_latency
ON slice.parent_id = event_latency.slice_id;


SELECT CREATE_FUNCTION(
  'InvalidNameOrNull(name STRING)',
  'STRING',
  'SELECT 
    CASE 
      WHEN
      $name not in ("GenerationToBrowserMain", "GenerationToRendererCompositor", "BrowserMainToRendererCompositor", "RendererCompositorQueueingDelay", "RendererCompositorToMain", "RendererCompositorProcessing", "RendererMainProcessing", "EndActivateToSubmitCompositorFrame", "SubmitCompositorFrameToPresentationCompositorFrame", "ArrivedInRendererCompositorToTermination",  "RendererCompositorStartedToTermination", "RendererMainFinishedToTermination", "RendererCompositorFinishedToTermination", "RendererMainStartedToTermination", "RendererCompositorFinishedToBeginImplFrame", "RendererCompositorFinishedToCommit", "RendererCompositorFinishedToEndCommit", "RendererCompositorFinishedToActivation", "RendererCompositorFinishedToEndActivate",  "RendererCompositorFinishedToSubmitCompositorFrame", "RendererMainFinishedToBeginImplFrame", "RendererMainFinishedToSendBeginMainFrame", "RendererMainFinishedToCommit", "RendererMainFinishedToEndCommit", "RendererMainFinishedToActivation", "RendererMainFinishedToEndActivate", "RendererMainFinishedToSubmitCompositorFrame", "BeginImplFrameToSendBeginMainFrame", "RendererCompositorFinishedToSendBeginMainFrame", "SendBeginMainFrameToCommit", "Commit", "EndCommitToActivation", "Activation")
        THEN $name
      ELSE NULL
    END'
);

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
  event_latency_track_id,
  event_latency_ts,
  event_latency_dur,
  event_type,
  max(CASE WHEN name = "GenerationToRendererCompositor" THEN dur end) GenerationToRendererCompositor_ns,
  max(CASE WHEN name = "GenerationToBrowserMain" THEN dur end) GenerationToBrowserMain_ns,
  max(CASE WHEN name = "BrowserMainToRendererCompositor" THEN dur end) BrowserMainToRendererCompositor_ns,
  max(CASE WHEN name = "RendererCompositorQueueingDelay" THEN dur end) RendererCompositorQueueingDelay_ns,
  max(CASE WHEN name = "RendererCompositorProcessing" THEN dur end) RendererCompositorProcessing_ns,
  max(CASE WHEN name = "RendererCompositorToMain" THEN dur end) RendererCompositorToMain_ns,
  max(CASE WHEN name = "RendererMainProcessing" THEN dur end) RendererMainProcessing_ns,

  max(CASE WHEN name = "ArrivedInRendererCompositorToTermination" THEN dur end) ArrivedInRendererCompositorToTermination_ns,
  max(CASE WHEN name = "RendererCompositorStartedToTermination" THEN dur end) RendererCompositorStartedToTermination_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToTermination" THEN dur end) RendererCompositorFinishedToTermination_ns,
  max(CASE WHEN name = "RendererMainStartedToTermination" THEN dur end) RendererMainStartedToTermination_ns,
  max(CASE WHEN name = "RendererMainFinishedToTermination" THEN dur end) RendererMainFinishedToTermination_ns,

  max(CASE WHEN name = "BeginImplFrameToSendBeginMainFrame" THEN dur end) BeginImplFrameToSendBeginMainFrame_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToSendBeginMainFrame" THEN dur end) RendererCompositorFinishedToSendBeginMainFrame_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToBeginImplFrame" THEN dur end) RendererCompositorFinishedToBeginImplFrame_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToCommit" THEN dur end) RendererCompositorFinishedToCommit_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToEndCommit" THEN dur end) RendererCompositorFinishedToEndCommit_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToActivation" THEN dur end) RendererCompositorFinishedToActivation_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToEndActivate" THEN dur end) RendererCompositorFinishedToEndActivate_ns,
  max(CASE WHEN name = "RendererCompositorFinishedToSubmitCompositorFrame" THEN dur end) RendererCompositorFinishedToSubmitCompositorFrame_ns,
  max(CASE WHEN name = "RendererMainFinishedToBeginImplFrame" THEN dur end) RendererMainFinishedToBeginImplFrame_ns,
  max(CASE WHEN name = "RendererMainFinishedToSendBeginMainFrame" THEN dur end) RendererMainFinishedToSendBeginMainFrame_ns,
  max(CASE WHEN name = "RendererMainFinishedToCommit" THEN dur end) RendererMainFinishedToCommit_ns,
  max(CASE WHEN name = "RendererMainFinishedToEndCommit" THEN dur end) RendererMainFinishedToEndCommit_ns,
  max(CASE WHEN name = "RendererMainFinishedToActivation" THEN dur end) RendererMainFinishedToActivation_ns,
  max(CASE WHEN name = "RendererMainFinishedToEndActivate" THEN dur end) RendererMainFinishedToEndActivate_ns,
  max(CASE WHEN name = "RendererMainFinishedToSubmitCompositorFrame" THEN dur end) RendererMainFinishedToSubmitCompositorFrame_ns,

  max(CASE WHEN name = "EndActivateToSubmitCompositorFrame" THEN dur end) EndActivateToSubmitCompositorFrame_ns,
  max(CASE WHEN name = "SubmitCompositorFrameToPresentationCompositorFrame" THEN dur end) SubmitCompositorFrameToPresentationCompositorFrame_ns,
  max(CASE WHEN name = "SendBeginMainFrameToCommit" THEN dur end) SendBeginMainFrameToCommit_ns,
  max(CASE WHEN name = "Commit" THEN dur end) Commit_ns,
  max(CASE WHEN name = "EndCommitToActivation" THEN dur end) EndCommitToActivation_ns,
  max(CASE WHEN name = "Activation" THEN dur end) Activation_ns,
-- This column indicates whether there are unknown breakdowns.
-- Contains: NULL if there are no unknown breakdowns, otherwise a list of unknown breakdows.
  group_concat(InvalidNameOrNull(name), ', ') as unknown_columns_error
FROM event_latency_breakdowns
GROUP BY event_latency_id;