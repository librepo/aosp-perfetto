// Copyright (C) 2022 The Android Open Source Project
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

import {assertExists} from '../../base/logging';
import {globals} from '../../frontend/globals';
import {autosaveConfigStore} from '../../frontend/record_config';
import {couldNotClaimInterface} from '../../frontend/recording/recording_modal';
import {Actions} from '../actions';
import {TRACE_SUFFIX} from '../constants';
import {TraceConfig} from '../protos';
import {currentDateHourAndMinute} from '../time';

import {genTraceConfig} from './recording_config_utils';
import {RecordingError, showRecordingModal} from './recording_error_handling';
import {
  RecordingTargetV2,
  TargetInfo,
  TracingSession,
  TracingSessionListener,
} from './recording_interfaces_v2';
import {
  ANDROID_WEBUSB_TARGET_FACTORY,
} from './target_factories/android_webusb_target_factory';
import {targetFactoryRegistry} from './target_factory_registry';
import {RECORDING_IN_PROGRESS} from './traced_tracing_session';

export enum RecordingState {
  NO_TARGET = 0,
  TARGET_SELECTED = 1,
  ASK_TO_FORCE_P1 = 2,
  AUTH_P1 = 3,
  TARGET_INFO_DISPLAYED = 4,
  ASK_TO_FORCE_P2 = 5,
  AUTH_P2 = 6,
  RECORDING = 7,
  WAITING_FOR_TRACE_DISPLAY = 8,
}

// Wraps a tracing session promise while the promise is being resolved (e.g.
// while we are awaiting for ADB auth).
class TracingSessionWrapper {
  private tracingSession?: TracingSession = undefined;
  private isCancelled = false;

  constructor(
      // TODO: maybe make these signatures types and add explanations
      private maybeClearState:
          (tracingSessionWrapper: TracingSessionWrapper,
           state?: RecordingState) => void,
      private maybeSetState:
          (tracingSessionWrapper: TracingSessionWrapper,
           state: RecordingState) => void) {}

  async start(
      traceConfig: TraceConfig, target: RecordingTargetV2,
      tracingSessionListener: TracingSessionListener) {
    const createSession = async () => {
      try {
        this.maybeSetState(this, RecordingState.AUTH_P2);
        globals.rafScheduler.scheduleFullRedraw();

        const session =
            await target.createTracingSession(tracingSessionListener);

        // We cancel the received trace if it is marked as cancelled. For
        // instance:
        // - The user clicked 'Start', then 'Stop' without authorizing, then
        // 'Start' and then authorized.
        if (this.isCancelled) {
          session.cancel();
          return;
        }

        this.tracingSession = session;
        this.maybeSetState(this, RecordingState.RECORDING);
        // When the session is reolved, the traceConfig has been instantiated.
        this.tracingSession.start(assertExists(traceConfig));
        globals.rafScheduler.scheduleFullRedraw();
      } catch (e) {
        tracingSessionListener.onError(e.message);
      }
    };

    // When we start recording, we always have a target.
    if (await target.canConnectWithoutContention()) {
      await createSession();
    } else {
      this.maybeSetState(this, RecordingState.ASK_TO_FORCE_P2);
      couldNotClaimInterface(
          createSession,
          () =>
              this.maybeClearState(this, RecordingState.TARGET_INFO_DISPLAYED));
    }
  }

  cancel() {
    if (!this.tracingSession) {
      this.isCancelled = true;
    } else {
      this.tracingSession.cancel();
    }
    this.maybeClearState(this);
  }

  stop() {
    if (!this.tracingSession) {
      this.isCancelled = true;
      this.maybeClearState(this);
    } else {
      this.tracingSession.stop();
      this.maybeClearState(this, RecordingState.WAITING_FOR_TRACE_DISPLAY);
    }
  }

  getTraceBufferUsage(): Promise<number>|undefined {
    if (!this.tracingSession) {
      return undefined;
    }
    return this.tracingSession.getTraceBufferUsage();
  }
}

export class RecordingPageController {
  bufferUsagePercentage: number = 0;
  // TODO: add some comments explaining what these fields do

  private tracingSessionListener: TracingSessionListener = {
    onTraceData: (trace: Uint8Array) => {
      globals.dispatch(Actions.openTraceFromBuffer({
        title: 'Recorded trace',
        buffer: trace.buffer,
        fileName: `trace_${currentDateHourAndMinute()}${TRACE_SUFFIX}`,
      }));
      // TODO: remove commented
      // this.state = RecordingState.TRACE_DISPLAYED;
      this.clearRecordingState();
    },
    onStatus:
        (message: string) => {
          // For the 'Recording in progress for 7000ms we don't show a modal.'
          if (message.startsWith(RECORDING_IN_PROGRESS)) {
            globals.dispatch(Actions.setRecordingStatus({status: message}));
          } else {
            // For messages such as 'Please allow USB debugging on your device,
            // which require a user action, we show a modal.
            showRecordingModal(message);
          }
        },
    onDisconnect:
        (errorMessage?: string) => {
          if (errorMessage) {
            showRecordingModal(errorMessage);
          }
          // TODO: should I change the state here?
          // TODO: find a more elegant way to set the final state
          this.clearRecordingState();
          this.onTargetChange();
        },
    onError:
        (message: string) => {
          showRecordingModal(message);
          // TODO: should I change the state here?
          this.clearRecordingState();
        },
  };
  private state: RecordingState = RecordingState.NO_TARGET;
  private recordingTargetV2?: RecordingTargetV2 = undefined;
  private tracingSessionWrapper?: TracingSessionWrapper = undefined;

  getState(): RecordingState {
    return this.state;
  }

  setState(state: RecordingState): void {
    this.state = state;
  }

  // TODO: find a way to just shed that the recording ended
  // resetState(): void {
  //   if (this.recordingTargetV2) {
  //     this.state =
  //   }
  //   this.state = RecordingState.NO_TARGET;
  // }

  getTargetInfo(): TargetInfo|undefined {
    if (!this.recordingTargetV2) {
      return undefined;
    }
    return this.recordingTargetV2.getInfo();
  }

  async selectTarget(selectedTarget?: RecordingTargetV2) {
    // If the selected target is the same as the previous one, we don't need to
    // do anything.
    if (selectedTarget === this.recordingTargetV2) {
      return;
    }

    // We assign the new target and redraw the page.
    this.recordingTargetV2 = selectedTarget;

    if (!this.recordingTargetV2) {
      this.state = RecordingState.NO_TARGET;
      globals.rafScheduler.scheduleFullRedraw();
      return;
    }
    this.state = RecordingState.TARGET_SELECTED;
    globals.rafScheduler.scheduleFullRedraw();

    const createSession = async () => {
      if (!this.recordingTargetV2) {
        return;
      }
      try {
        this.state = RecordingState.AUTH_P1;
        globals.rafScheduler.scheduleFullRedraw();
        await this.recordingTargetV2.fetchTargetInfo(
            this.tracingSessionListener);
        this.state = RecordingState.TARGET_INFO_DISPLAYED;
        globals.rafScheduler.scheduleFullRedraw();
        // TODO: should we do globals.rafScheduler.scheduleFullRedraw here?
      } catch (e) {
        this.tracingSessionListener.onError(e.message);
      }
    };

    if (await this.recordingTargetV2.canConnectWithoutContention()) {
      await createSession();
    } else {
      this.state = RecordingState.ASK_TO_FORCE_P1;
      couldNotClaimInterface(
          createSession, () => this.state = RecordingState.TARGET_SELECTED);
    }
  }

  async addAndroidDevice(): Promise<void> {
    try {
      const target =
          await targetFactoryRegistry.get(ANDROID_WEBUSB_TARGET_FACTORY)
              .connectNewTarget();
      await this.selectTarget(target);
    } catch (e) {
      if (e instanceof RecordingError) {
        showRecordingModal(e.message);
      } else {
        throw e;
      }
    }
  }

  onTargetSelection(targetName: string): void {
    const allTargets = targetFactoryRegistry.listTargets();
    this.selectTarget(
        allTargets.find((t) => t.getInfo().name === targetName) ||
        allTargets[0]);
  }

  onTargetChange() {
    const allTargets = targetFactoryRegistry.listTargets();
    if (this.recordingTargetV2 && allTargets.includes(this.recordingTargetV2)) {
      globals.rafScheduler.scheduleFullRedraw();
      return;
    }
    this.selectTarget(allTargets[0]);
  }

  async onStartRecordingPressed(): Promise<void> {
    location.href = '#!/record/instructions';
    autosaveConfigStore.save(globals.state.recordConfig);

    const target = assertExists(this.recordingTargetV2);
    const targetInfo = target.getInfo();
    if (targetInfo.targetType === 'ANDROID' ||
        targetInfo.targetType === 'CHROME') {
      globals.logging.logEvent(
          'Record Trace',
          `Record trace (${targetInfo.targetType}${targetInfo.targetType})`);
      const traceConfig =
          genTraceConfig(globals.state.recordConfig, targetInfo);

      const maybeClearState =
          (tracingSessionWrapper: TracingSessionWrapper,
           state?: RecordingState) => {
            if (tracingSessionWrapper === this.tracingSessionWrapper) {
              this.clearRecordingState(state);
            }
          };

      const maybeSetState =
          (tracingSessionWrapper: TracingSessionWrapper,
           state: RecordingState) => {
            if (tracingSessionWrapper === this.tracingSessionWrapper) {
              this.setState(state);
            }
          };

      this.tracingSessionWrapper =
          new TracingSessionWrapper(maybeClearState, maybeSetState);
      this.tracingSessionWrapper.start(
          traceConfig, target, this.tracingSessionListener);
    }
  }

  onCancel() {
    // The 'Cancel' button will only be shown after a `tracingSessionWrapper`
    // is created.
    assertExists(this.tracingSessionWrapper).cancel();
  }

  onStop() {
    // The 'Stop' button will only be shown after a `tracingSessionWrapper`
    // is created.
    assertExists(this.tracingSessionWrapper).stop();
  }

  // TODO: review how this method works and if I can split it
  async fetchBufferUsage(): Promise<void> {
    if (!this.tracingSessionWrapper) {
      return;
    }
    // TODO: what about when some messages are lost, will the bar return to
    // 0?
    this.bufferUsagePercentage =
        await this.tracingSessionWrapper.getTraceBufferUsage() || 0;
    globals.rafScheduler.scheduleFullRedraw();
  }

  private clearRecordingState(
      newState: RecordingState = RecordingState.TARGET_INFO_DISPLAYED): void {
    this.bufferUsagePercentage = 0;
    this.tracingSessionWrapper = undefined;
    this.state = newState;
    globals.dispatch(Actions.setRecordingStatus({status: undefined}));
    // Redrawing because this method has changed the RecordingState, which will
    // affect the display of the record_page.
    globals.rafScheduler.scheduleFullRedraw();
  }
}
