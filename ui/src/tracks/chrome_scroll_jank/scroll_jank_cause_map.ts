// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

export enum CauseProcess {
  UNKNOWN,
  BROWSER,
  RENDERER,
  GPU,
  // TODO: Android OS, etc..
}

export interface ScrollJankCause {
  process: CauseProcess, thread: string,
}

export interface EventLatencyStageDetails {
  description: string, jankCauses: ScrollJankCause[],
}

export interface ScrollJankCauseDictionary {
  [key: string]: EventLatencyStageDetails;
}

// TODO(b/278844325): use a common source of truth (e.g. JSON from chromium)
// to populate this global value.
export const EVENT_LATENCY_CAUSE_MAP: ScrollJankCauseDictionary = {
  'GenerationToBrowserMain':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'GenerationToRendererCompositor':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'BrowserMainToRendererCompositor': {
    description: '',
    jankCauses: [
      {process: CauseProcess.BROWSER, thread: 'CrBrowserMain'},
      {process: CauseProcess.RENDERER, thread: 'Chrome_ChildIOThread'},
      {process: CauseProcess.RENDERER, thread: 'Compositor'},
    ],
  },
  'RendererCompositorQueueingDelay':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorToMain':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorProcessing':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainProcessing':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'EndActivateToSubmitCompositorFrame': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'Compositor'}],
  },
  'SubmitCompositorFrameToPresentationCompositorFrame': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'CrRendererMain'}],
  },
  'ArrivedInRendererCompositorToTermination':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorStartedToTermination':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainFinishedToTermination':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToTermination':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainStartedToTermination':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToBeginImplFrame':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToCommit':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToEndCommit':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToActivation':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToEndActivate':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToSubmitCompositorFrame':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainFinishedToBeginImplFrame':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainFinishedToSendBeginMainFrame':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainFinishedToCommit':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainFinishedToEndCommit':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainFinishedToActivation':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererMainFinishedToEndActivate': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'Compositor'}],
  },
  'RendererMainFinishedToSubmitCompositorFrame': {
    description: '',
    jankCauses: [
      {process: CauseProcess.RENDERER, thread: 'Compositor'},
      // TODO - Android OS
      {process: CauseProcess.GPU, thread: 'VizCompositorThread'},
    ],
  },
  'BeginImplFrameToSendBeginMainFrame':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'RendererCompositorFinishedToSendBeginMainFrame':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'SendBeginMainFrameToCommit': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'Compositor'}],
  },
  'Commit': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'Compositor'}],
  },
  'EndCommitToActivation': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'Compositor'}],
  },
  'Activation': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'Compositor'}],
  },

  // Sub-causes
  'SubmitToReceiveCompositorFrame': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'CrRendererMain'}],
  },
  'ReceivedCompositorFrameToStartDraw': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'CrRendererMain'}],
  },
  'StartDrawToSwapStart': {
    description: '',
    jankCauses: [
      {process: CauseProcess.RENDERER, thread: 'CrRendererMain'},
      {process: CauseProcess.RENDERER, thread: 'Compositor'},
      // TODO - Android OS
      {process: CauseProcess.GPU, thread: 'VizCompositorThread'},
    ],
  },
  'SwapStartToSwapEnd': {
    description: '',
    jankCauses: [{process: CauseProcess.RENDERER, thread: 'CrRendererMain'}],
  },
  'SwapStartToBufferAvailable':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'BufferAvailableToBufferReady':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'BufferReadyToLatch': {description: '', jankCauses: [] as ScrollJankCause[]},
  'LatchToSwapEnd': {description: '', jankCauses: [] as ScrollJankCause[]},
  'SwapEndToPresentationCompositorFrame':
      {description: '', jankCauses: [] as ScrollJankCause[]},
};
