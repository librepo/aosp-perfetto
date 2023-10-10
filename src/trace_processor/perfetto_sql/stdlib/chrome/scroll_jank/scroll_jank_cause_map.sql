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

-- Source of truth of the descriptions of EventLatency-based scroll jank causes.
--
-- @column event_latency_stage     The name of the EventLatency stage.
-- @column cause_process           The process where the cause of scroll jank
--                                 occurred.
-- @column cause_thread            The thread where the cause of scroll jank
--                                 occurred.
-- @column cause_description       A description of the cause of scroll jank.
CREATE TABLE chrome_scroll_jank_cause_descriptions (
  event_latency_stage TEXT NOT NULL,
  cause_process TEXT,
  cause_thread TEXT,
  cause_description TEXT
);

INSERT INTO chrome_scroll_jank_cause_descriptions
VALUES
('GenerationToBrowserMain', 'Platform', NULL,
  'AndroidOS can delay input by not immediately reading/writing from the ' ||
  'input reader/dispatcher or through extra scheduling delay for required ' ||
  'threads.'),
('GenerationToBrowserMain', 'Browser', 'CrBrowserMain',
  'Browser Main thread (CrBrowserMain) is busy.'),
('TouchRendererHandlingToBrowserMain', 'Renderer', 'CrRendererMain',
  'Blocking touch moves are covered by this stage.'),
('BrowserMainToRendererCompositor', 'Browser', 'CrBrowserMain',
  'Android Scheduling issues.'),
('BrowserMainToRendererCompositor', 'Renderer', 'Chrome_ChildIOThread',
  'The Renderer IO thread is busy.'),
('BrowserMainToRendererCompositor', 'Renderer', 'Compositor',
  'The Renderer Compositor is busy.'),
('RendererCompositorQueueingDelay', 'Renderer', 'Compositor',
  'The renderer needs to decide to produce a frame in response to a ' ||
  'BeginFrame signal. Sometimes it can not because it is waiting on the ' ||
  'RendererMain thread to do touch targeting or javascript handling or ' ||
  'other such things causing a long queuing delay after it has already ' ||
  'started the scroll (so the TouchStart has been processed).'),
('RendererCompositorQueueingDelay', 'GPU', '',
  'Waiting for a BeginFrame to be sent.'),
('RendererCompositorQueueingDelay', 'Platform', NULL, ''),
('EndActivateToSubmitCompositorFrame', 'Renderer', 'Compositor',
  'The GPU is busy.'),
('SubmitCompositorFrameToPresentationCompositorFrame', 'Renderer', 'CrRendererMain', ''),
('ArrivedInRendererCompositorToTermination', '', '', ''),
('RendererCompositorStartedToTermination', '', '', ''),
('RendererMainFinishedToTermination', '', '', ''),
('RendererCompositorFinishedToTermination', '', '', ''),
('RendererMainStartedToTermination', '', '', ''),
('RendererCompositorFinishedToBeginImplFrame', 'GPU', 'VizCompositorThread', ''),
('RendererCompositorFinishedToCommit', '', '', ''),
('RendererCompositorFinishedToEndCommit', 'Renderer', 'CrRendererMain', ''),
('RendererCompositorFinishedToEndCommit', 'Platform', NULL, ''),
('RendererCompositorFinishedToActivation', 'GPU', 'surfaceflinger', ''),
('RendererCompositorFinishedToEndActivate', '', '', ''),
('RendererCompositorFinishedToSubmitCompositorFrame', 'Platform', NULL, ''),
('RendererCompositorFinishedToSubmitCompositorFrame', 'GPU', 'surfaceflinger', ''),
('RendererMainFinishedToBeginImplFrame', 'Renderer', '', ''),
('RendererMainFinishedToSendBeginMainFrame', 'Renderer', '', ''),
('RendererMainFinishedToCommit', 'Renderer', '', ''),
('BeginImplFrameToSendBeginMainFrame', 'GPU', 'VizCompositorThread', ''),
('RendererCompositorFinishedToSendBeginMainFrame', 'GPU', 'VizCompositorThread', ''),
('SendBeginMainFrameToCommit', 'Renderer', 'Compositor', ''),
('Commit', 'Renderer', 'Compositor',
  'The Renderer Main thread (CrRendererMain) is blocked during the copying ' ||
  'process.'),
('EndCommitToActivation', 'Renderer', 'Compositor', ''),
('Activation', 'Renderer', 'Compositor', ''),
('SubmitToReceiveCompositorFrame', 'Renderer', 'CrRendererMain', ''),
('ReceiveCompositorFrameToStartDraw', 'Renderer', 'CrRendererMain', ''),
('StartDrawToSwapStart', 'Renderer', 'CrRendererMain', ''),
('StartDrawToSwapStart', 'Renderer', 'Compositor', ''),
('StartDrawToSwapStart', 'GPU', 'VizCompositorThread', ''),
('StartDrawToSwapStart', 'Platform', NULL, ''),
('SwapStartToBufferAvailable', '', '', ''),
('BufferAvailableToBufferReady', '', '', ''),
('BufferReadyToLatch', '', '', ''),
('LatchToSwapEnd', '', '', ''),
('SwapEndToPresentationCompositorFrame', '', '', '');
