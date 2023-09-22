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

CREATE TABLE internal_event_latency_stages (
    name TEXT NOT NULL,
    description TEXT
);

INSERT INTO internal_event_latency_stages
VALUES
('TouchRendererHandlingToBrowserMain',
  'When a Touch Event has to be handled by the website before converting to ' ||
  'a scroll. This section denotes how long it took for that processing to ' ||
  'occur.'),
('GenerationToBrowserMain',
  'Generation measures the time from the OS provided timestamp to when the ' ||
  'Chrome Browser Main thread (CrBrowserMain) began to process the input.'),
('GenerationToRendererCompositor',
  'This stage is an artificial TOUCH_PRESS that the browser injects a ' ||
  'kTouchScrolLStarted event See PrependTouchScrollNotification in the ' ||
  'code. It measures from the time on the browser to when the ' ||
  'RendererCompositor receives it after IPC delay.'),
('BrowserMainToRendererCompositor',
  'Inputs goes from the Browser to Renderer. This stage also includes a ' ||
  'queuing (on the IPC thread as well as the renderer compositor thread) to ' ||
  'the Renderer'),
('RendererCompositorQueueingDelay',
  'Events are queued in the Renderer for coalescing (first input when ' ||
  'queue is empty is not the coalesced input) while waiting for a ' ||
  'BeginFrame signal. A new BeginFrame appears every vsync time interval.'),
('RendererCompositorToMain',
  'Tracks the time from the renderer compositor to when the Renderer Main ' ||
  '(CrRendererMain) starts processing them, only seen on certain events.'),
('RendererCompositorProcessing',
  'The time spent processing updates to the frame on the compositor in ' ||
  'response to the BeginFrame signal.'),
('RendererMainProcessing',
  'the time spent processing updates to the frame on the Renderer Main ' ||
  '(CrRendererMain) in response to the BeginFrame signal.'),
('EndActivateToSubmitCompositorFrame',
  'The Renderer Compositor waits for the GPU to flush a frame to submit a ' ||
  'new one.'),
('SubmitCompositorFrameToPresentationCompositorFrame',
  'The time from the first Renderer Frame received to when the system ' ||
  'presented the fully composited frame on the screen. Note that on some ' ||
  'systems/apps this is incomplete/inaccurate due to lack of feedback ' ||
  'timestamps from the platform (Mac, iOS, Android Webview, etc).'),
('ArrivedInRendererCompositorToTermination',
  'ToTermination means that this input was decided to either be ignored or ' ||
  'merged into another frame being produced. This could be a dropped frame, ' ||
  'or just a normal coalescing.'),
('RendererCompositorStartedToTermination',
  'ToTermination means that this input was decided to either be ignored or ' ||
  'merged into another frame being produced. This could be a dropped frame, ' ||
  'or just a normal coalescing.'),
('RendererMainFinishedToTermination',
  'ToTermination means that this input was decided to either be ignored or ' ||
  'merged into another frame being produced. This could be a dropped frame, ' ||
  'or just a normal coalescing.'),
('RendererCompositorFinishedToTermination',
  'ToTermination means that this input was decided to either be ignored or ' ||
  'merged into another frame being produced. This could be a dropped frame, ' ||
  'or just a normal coalescing.'),
('RendererMainStartedToTermination',
  'ToTermination means that this input was decided to either be ignored or ' ||
  'merged into another frame being produced. This could be a dropped frame, ' ||
  'or just a normal coalescing.'),
('RendererCompositorFinishedToBeginImplFrame',
  'The Renderer Compositor has finished producing a frame but was unable to ' ||
  'submit it immediately. Thus it is now waiting for the next BeginFrame ' ||
  'from the GPU VizCompositor.'),
('RendererCompositorFinishedToCommit',
  'The Renderer Compositor has finished its work and we have started to ' ||
  'commit the Current Tree state from the Renderer Main (CrRendererMain) ' ||
  'thread.'),
('RendererCompositorFinishedToEndCommit',
  'Covers the time from the Renderer Compositor finishing processing to the ' ||
  'Renderer Main (CrRendererMain) both starting and finishing the commit'),
('RendererCompositorFinishedToActivation',
  'Activation without a previous commit (not as a stage with ToEndCommit). ' ||
  'Activation occurs on the Renderer Compositor Thread after it has be ' ||
  'notified of a fully committed RendererMain tree.'),
('RendererCompositorFinishedToEndActivate',
  'The Renderer Compositor has finished processing and activating the Tree.'),
('RendererCompositorFinishedToSubmitCompositorFrame',
  'Processing does not need to wait for a commit (can do an early out) for ' ||
  'activation and can go straight to providing the frame to the GPU' ||
  'VizCompositor. The Renderer Compositor is waiting for the GPU to flush a ' ||
  'frame so that it can then submit a new frame.'),
('RendererMainFinishedToBeginImplFrame',
  'This occurs when the input was sent first to the RendererMain thread and ' ||
  'now requires the Renderer Compositor to react. This is waiting for a ' ||
  'BeginFrame signal.'),
('RendererMainFinishedToSendBeginMainFrame',
  'The Renderer Main (CrRendererMain) thread is waiting for BeginMainFrame.'),
('RendererMainFinishedToCommit',
  'The Renderer Main (CrRendererMain) is ready to commit its work to the ' ||
  'Renderer Compositor.'),
('BeginImplFrameToSendBeginMainFrame',
  'The Renderer Compositor has received the BeginFrame signal from the GPU ' ||
  'VizCompositor, and now needs to send it to the Renderer Main thread ' ||
  '(CrRendererMain).'),
('RendererCompositorFinishedToSendBeginMainFrame',
  'The Renderer Compositor is waiting for a BeginFrame from the GPU ' ||
  'VizCompositor, and it expects to have to do work on the Renderer Main ' ||
  'thread (CrRendererMain), so we are waiting for a BeginMainFrame'),
('SendBeginMainFrameToCommit',
  'Adding updates (such as HandleInputEvents, Animate, StyleUpdate and ' ||
  'LayoutUpdate) on the Renderer Main thread (CrRendererMain).'),
('Commit',
  'The Renderer Main thread (CrRendererMain) commits updates back to ' ||
  'Renderer Compositor for activation. Specifically, the main thread copies ' ||
  'its own version of layer tree onto the pending tree on the compositor ' ||
  'thread. The main thread is blocked during the copying process.'),
('EndCommitToActivation',
  'Commit is ready and waiting for activation.'),
('Activation',
   'Activation is the process of pushing layer trees and properties from ' ||
   'the pending tree to the active tree on the Renderer Compositor.'),
('SubmitToReceiveCompositorFrame',
  'This involves sending an IPC (IPC thread in the GPU process and the ' ||
  'VizCompositor thread).'),
('ReceiveCompositorFrameToStartDraw',
  'This is the tree of dependencies that the GPU VizCompositor is waiting ' ||
  'for things to arrive. That is creating a single frame for multiple ' ||
  'compositor frames. It measures from the first frame received to when all ' ||
  'frames (or timeouts have occured) and we start drawing. It can be ' ||
  'blocked by other processes (e.g to draw a toolbar it waiting for ' ||
  'information from the Browser) as it waits for timeouts or frames to be ' ||
  'provided.'),
('StartDrawToSwapStart',
  'When all compositing sources are done, or compositing deadline passes, ' ||
  'the viz thread takes all the latest composited surfaces and issues the ' ||
  'software draw instructions to layer the composited tiles, this substage ' ||
  'ends when the swap starts on Gpu CompositorGpuThread.'),
('SwapStartToBufferAvailable',
  'Substage of stage "Swap" when the framebuffer is prepared by the system ' ||
  'and the fence Chrome waits on before writing is signalled, and Chrome ' ||
  'can start transferring the new frame.'),
('BufferAvailableToBufferReady',
  'Substage of stage "Swap" when Chrome is transfering a new frame to when ' ||
  'it has finished completely. a frame to the framebuffer.'),
('BufferReadyToLatch',
  'Substage of stage "Swap" when the system latches and is ready to use the ' ||
  'frame, and then it can get to work producing the final frame.'),
('LatchToSwapEnd',
  'Substage of stage "Swap" when the latch has finished until the frame is ' ||
  'fully swapped and in the queue of frames to be presented.'),
('SwapEndToPresentationCompositorFrame',
  'Presenting frame on the screen (pixels became visible).');

CREATE TABLE internal_scroll_jank_causes (
  event_latency_stage TEXT NOT NULL,
  cause_process TEXT,
  cause_thread TEXT,
  cause_description TEXT
);

INSERT INTO internal_scroll_jank_causes
VALUES
('GenerationToBrowserMain', 'Platform', '',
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
('RendererCompositorQueueingDelay', 'Platform', '', ''),
('EndActivateToSubmitCompositorFrame', 'Renderer', 'Compositor',
  'The GPU is busy.'),
('SubmitCompositorFrameToPresentationCompositorFrame', 'Renderer', 'CrRendererMain', ''),
('ArrivedInRendererCompositorToTermination', '', '', ''),
('RendererCompositorStartedToTermination', '', '', ''),
('RendererMainFinishedToTermination', '', '', ''),
('RendererCompositorFinishedToTermination', '', '', ''),
('RendererMainStartedToTermination', '', '', ''),
('RendererCompositorFinishedToBeginImplFrame', 'GPU', 'VizCompositor', ''),
('RendererCompositorFinishedToCommit', '', '', ''),
('RendererCompositorFinishedToEndCommit', 'Renderer', 'CrRendererMain', ''),
('RendererCompositorFinishedToEndCommit', 'Platform', '', ''),
('RendererCompositorFinishedToActivation', 'GPU', 'SurfaceFlinger', ''),
('RendererCompositorFinishedToEndActivate', '', '', ''),
('RendererCompositorFinishedToSubmitCompositorFrame', 'Platform', '', ''),
('RendererCompositorFinishedToSubmitCompositorFrame', 'GPU', 'SurfaceFlinger', ''),
('RendererMainFinishedToBeginImplFrame', 'Renderer', '', ''),
('RendererMainFinishedToSendBeginMainFrame', 'Renderer', '', ''),
('RendererMainFinishedToCommit', 'Renderer', '', ''),
('RendererMainFinishedToEndCommit', 'Renderer', '', ''),
('RendererMainFinishedToActivation', 'Renderer', '', ''),
('RendererMainFinishedToEndActivate', 'Renderer', 'Compositor', ''),
('RendererMainFinishedToSubmitCompositorFrame', 'Renderer', 'Compositor', ''),
('RendererMainFinishedToSubmitCompositorFrame', 'GPU', 'VizCompositor', ''),
('RendererMainFinishedToSubmitCompositorFrame', 'Platform', '', ''),
('BeginImplFrameToSendBeginMainFrame', 'GPU', 'VizCompositor', ''),
('RendererCompositorFinishedToSendBeginMainFrame', 'GPU', 'VizCompositor', ''),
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
('StartDrawToSwapStart', 'GPU', 'VizCompositor', ''),
('StartDrawToSwapStart', 'Platform', '', ''),
('SwapStartToBufferAvailable', '', '', ''),
('BufferAvailableToBufferReady', '', '', ''),
('BufferReadyToLatch', '', '', ''),
('LatchToSwapEnd', '', '', ''),
('SwapEndToPresentationCompositorFrame', '', '', '');

-- Source of truth of many possible scroll jank causes based on stages of
-- EventLatency.
--
-- @column name                    The name of the EventLatency stage.
-- @column description             A description of the EventLatency stage.
-- @column cause_process           A process on which scroll jank may occur
--                                 during this stage of EventLatency.
-- @column cause_thread            The thread on the above-mentioned process on
--                                 which scroll jank may occur during this stage
--                                 of EventLatency.
-- @column cause_description       A description of the cause of scroll jank at
--                                 this particular EventLatency stage + process
--                                 + thread combination.
CREATE VIEW chrome_scroll_jank_causes AS
SELECT
  causes.event_latency_stage AS name,
  stages.description,
  causes.cause_process,
  causes.cause_thread,
  causes.cause_description
FROM internal_scroll_jank_causes causes
  LEFT JOIN internal_event_latency_stages stages
  ON causes.event_latency_stage = stages.name;

--
-- The below code is used to validate that we have the full set of EventLatency
-- stages.
--

CREATE VIEW internal_current_trace_event_latency_stages AS
SELECT
  DISTINCT descendant.name AS name
FROM slice
  JOIN DESCENDENT_SLICE(id) AS descendant
WHERE slice.name = 'EventLatency';

SELECT
  name,
  description
FROM internal_event_latency_stages
UNION ALL
SELECT
  name,
  '"UNKNOWN STAGE file a bug against Speed>Tracing component to add a ' ||
  'description.' AS description
FROM internal_current_trace_event_latency_stages
WHERE name NOT IN (SELECT name FROM internal_event_latency_stages);
