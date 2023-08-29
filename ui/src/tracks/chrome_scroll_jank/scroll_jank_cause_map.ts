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

export enum CauseThread {
  UNKNOWN,
  BROWSER_MAIN = 'CrBrowserMain',
  RENDERER_MAIN = 'CrRendererMain',
  COMPOSITOR = 'Compositor',
  CHROME_CHILD_IO_THREAD = 'Chrome_ChildIOThread',
  VIZ_COMPOSITOR = 'VizCompositorThread'
}

export interface ScrollJankCause {
  description: string;
  process: CauseProcess;
  thread: CauseThread;
}

export interface EventLatencyStageDetails {
  description: string;
  jankCauses: ScrollJankCause[];
}

export interface ScrollJankCauseDictionary {
  // Key corresponds with the EventLatency stage.
  [key: string]: EventLatencyStageDetails;
}

// TODO(b/278844325): use a common source of truth (e.g. JSON from chromium)
// to populate this global value.
export const EVENT_LATENCY_CAUSE_MAP: ScrollJankCauseDictionary = {
  'GenerationToBrowserMain': {
    description: '',
    jankCauses: [
      // TODO: add Android OS.
      {
        description: '',
        process: CauseProcess.BROWSER,
        thread: CauseThread.BROWSER_MAIN,
      },
    ],
  },
  'GenerationToRendererCompositor':
      {description: '', jankCauses: [] as ScrollJankCause[]},
  'BrowserMainToRendererCompositor': {
    description: '',
    jankCauses: [
      {
        description: '',
        process: CauseProcess.BROWSER,
        thread: CauseThread.BROWSER_MAIN,
      },
      {
        description: '',
        process: CauseProcess.RENDERER,
        thread: CauseThread.CHROME_CHILD_IO_THREAD,
      },
      {
        description: '',
        process: CauseProcess.RENDERER,
        thread: CauseThread.COMPOSITOR,
      },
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
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.COMPOSITOR,
    }],
  },
  'SubmitCompositorFrameToPresentationCompositorFrame': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.RENDERER_MAIN,
    }],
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
  'RendererCompositorFinishedToBeginImplFrame': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.GPU,
      thread: CauseThread.VIZ_COMPOSITOR,
    }],
  },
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
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.COMPOSITOR,
    }],
  },
  'RendererMainFinishedToSubmitCompositorFrame': {
    description: '',
    jankCauses: [
      {
        description: '',
        process: CauseProcess.RENDERER,
        thread: CauseThread.COMPOSITOR,
      },
      // TODO - Android OS
      {
        description: '',
        process: CauseProcess.GPU,
        thread: CauseThread.VIZ_COMPOSITOR,
      },
    ],
  },
  'BeginImplFrameToSendBeginMainFrame': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.GPU,
      thread: CauseThread.VIZ_COMPOSITOR,
    }],
  },
  'RendererCompositorFinishedToSendBeginMainFrame': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.GPU,
      thread: CauseThread.VIZ_COMPOSITOR,
    }],
  },
  'SendBeginMainFrameToCommit': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.COMPOSITOR,
    }],
  },
  'Commit': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.COMPOSITOR,
    }],
  },
  'EndCommitToActivation': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.COMPOSITOR,
    }],
  },
  'Activation': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.COMPOSITOR,
    }],
  },

  // Sub-causes
  'SubmitToReceiveCompositorFrame': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.RENDERER_MAIN,
    }],
  },
  'ReceivedCompositorFrameToStartDraw': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.RENDERER_MAIN,
    }],
  },
  'StartDrawToSwapStart': {
    description: '',
    jankCauses: [
      {
        description: '',
        process: CauseProcess.RENDERER,
        thread: CauseThread.RENDERER_MAIN,
      },
      {
        description: '',
        process: CauseProcess.RENDERER,
        thread: CauseThread.COMPOSITOR,
      },
      // TODO - Android OS
      {
        description: '',
        process: CauseProcess.GPU,
        thread: CauseThread.VIZ_COMPOSITOR,
      },
    ],
  },
  'SwapStartToSwapEnd': {
    description: '',
    jankCauses: [{
      description: '',
      process: CauseProcess.RENDERER,
      thread: CauseThread.RENDERER_MAIN,
    }],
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
