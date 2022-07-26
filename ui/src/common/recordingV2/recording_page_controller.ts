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

import {
  BUFFER_USAGE_INCORRECT_FORMAT,
  BUFFER_USAGE_NOT_ACCESSIBLE,
} from './chrome_utils';
import {genTraceConfig} from './recording_config_utils';
import {RecordingError, showRecordingModal} from './recording_error_handling';
import {
  RecordingTargetV2,
  TargetInfo,
  TracingSession,
  TracingSessionListener,
} from './recording_interfaces_v2';
import {
  ANDROID_WEBSOCKET_TARGET_FACTORY,
  AndroidWebsocketTargetFactory,
} from './target_factories/android_websocket_target_factory';
import {
  ANDROID_WEBUSB_TARGET_FACTORY,
} from './target_factories/android_webusb_target_factory';
import {targetFactoryRegistry} from './target_factory_registry';
import {RECORDING_IN_PROGRESS} from './traced_tracing_session';

const ADB_WEBSOCKET_URL = 'ws://127.0.0.1:8037/adb';

// The recording page can be in any of these states. It can transition between
// states:
// a) because of a user actions - pressing a UI button('Start', 'Stop',
//    'Cancel', 'Force reset' of the target), selecting a different target in
//    the UI, authorizing authentication on an Android device,
//    pulling the cable which connects an Android device.
// b) automatically - if there is no need to reset the device or if the user
//    has previously authorised the device to be debugged via USB.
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
  // We only execute the logic in the callbacks if this TracingSessionWrapper
  // is the one referenced by the controller. Otherwise this can hold a
  // tracing session which the user has already cancelled, so it shouldn't
  // influence the UI.
  private tracingSessionListener: TracingSessionListener = {
    onTraceData: (trace: Uint8Array) => {
      this.maybeExecuteTracingSessionCallback(this, () => {
        globals.dispatch(Actions.openTraceFromBuffer({
          title: 'Recorded trace',
          buffer: trace.buffer,
          fileName: `trace_${currentDateHourAndMinute()}${TRACE_SUFFIX}`,
        }));
      }, true /* shouldClearRecordingState */, false /* shouldChangeTarget */);
    },
    onStatus:
        (message: string) => {
          this.maybeExecuteTracingSessionCallback(
              this,
              () => {
                // For the 'Recording in progress for 7000ms we don't show a
                // modal.'
                if (message.startsWith(RECORDING_IN_PROGRESS)) {
                  globals.dispatch(
                      Actions.setRecordingStatus({status: message}));
                } else {
                  // For messages such as 'Please allow USB debugging on your
                  // device, which require a user action, we show a modal.
                  showRecordingModal(message);
                }
              },
              false /* shouldClearRecordingState */,
              false /* shouldChangeTarget */);
        },
    onDisconnect:
        (errorMessage?: string) => {
          this.maybeExecuteTracingSessionCallback(
              this,
              () => {
                if (errorMessage) {
                  showRecordingModal(errorMessage);
                }
              },
              true /* shouldClearRecordingState */,
              true /* shouldChangeTarget */);
        },
    onError:
        (errorMessage: string) => {
          this.maybeExecuteTracingSessionCallback(
              this,
              () => {
                showRecordingModal(errorMessage);
              },
              true /* shouldClearRecordingState */,
              false /* shouldChangeTarget */);
        },
  };

  constructor(
      private target: RecordingTargetV2,
      private maybeSetState:
          (tracingSessionWrapper: TracingSessionWrapper,
           state: RecordingState) => void,
      private maybeClearRecordingState:
          (tracingSessionWrapper: TracingSessionWrapper,
           newState?: RecordingState) => void,
      private maybeExecuteTracingSessionCallback:
          (tracingSessionWrapper: TracingSessionWrapper, callback: () => void,
           shouldClearRecordingState: boolean,
           shouldChangeTarget: boolean) => void) {}

  async start(traceConfig: TraceConfig) {
    const createSession = async () => {
      try {
        this.maybeSetState(this, RecordingState.AUTH_P2);

        const session =
            await this.target.createTracingSession(this.tracingSessionListener);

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
        // When the session is resolved, the traceConfig has been instantiated.
        this.tracingSession.start(assertExists(traceConfig));
      } catch (e) {
        this.tracingSessionListener.onError(e.message);
      }
    };

    if (await this.target.canConnectWithoutContention()) {
      await createSession();
    } else {
      // If we need to reset the connection to be able to connect, we ask
      // the user if they want to reset the connection.
      this.maybeSetState(this, RecordingState.ASK_TO_FORCE_P2);
      couldNotClaimInterface(
          createSession,
          () => this.maybeClearRecordingState(
              this, RecordingState.TARGET_INFO_DISPLAYED));
    }
  }

  async fetchTargetInfo() {
    const createSession = async () => {
      try {
        this.maybeSetState(this, RecordingState.AUTH_P1);
        await this.target.fetchTargetInfo(this.tracingSessionListener);
        this.maybeSetState(this, RecordingState.TARGET_INFO_DISPLAYED);
      } catch (e) {
        this.tracingSessionListener.onError(e.message);
      }
    };

    if (await this.target.canConnectWithoutContention()) {
      await createSession();
    } else {
      // If we need to reset the connection to be able to connect, we ask
      // the user if they want to reset the connection.
      this.maybeSetState(this, RecordingState.ASK_TO_FORCE_P1);
      couldNotClaimInterface(
          createSession,
          () => this.maybeSetState(this, RecordingState.TARGET_SELECTED));
    }
  }

  cancel() {
    if (!this.tracingSession) {
      this.isCancelled = true;
    } else {
      this.tracingSession.cancel();
    }
    this.maybeClearRecordingState(this);
  }

  stop() {
    if (!this.tracingSession) {
      this.isCancelled = true;
      this.maybeClearRecordingState(this);
    } else {
      this.tracingSession.stop();
      this.maybeClearRecordingState(
          this, RecordingState.WAITING_FOR_TRACE_DISPLAY);
    }
  }

  getTraceBufferUsage(): Promise<number> {
    if (!this.tracingSession) {
      throw new RecordingError(BUFFER_USAGE_NOT_ACCESSIBLE);
    }
    return this.tracingSession.getTraceBufferUsage();
  }
}

// Keeps track of the state the Ui is in. Has methods which are executed on
// user actions such as starting/stopping/cancelling a tracing session.
export class RecordingPageController {
  // State of the recording page. This is set by user actions and/or automatic
  // transitions. This is queried by the UI in order to
  private state: RecordingState = RecordingState.NO_TARGET;
  // Currently selected target.
  private target?: RecordingTargetV2 = undefined;
  // We wrap the tracing session in an object, because for some targets
  // (Ex: Android) it is only created after we have succesfully authenticated
  // with the target.
  private tracingSessionWrapper?: TracingSessionWrapper = undefined;
  // How much of the buffer is used for the current tracing session.
  private bufferUsagePercentage: number = 0;

  getBufferUsagePercentage(): number {
    return this.bufferUsagePercentage;
  }

  getState(): RecordingState {
    return this.state;
  }

  maybeSetState(
      tracingSessionWrapper: TracingSessionWrapper,
      state: RecordingState): void {
    if (this.tracingSessionWrapper === tracingSessionWrapper) {
      this.state = state;
      globals.rafScheduler.scheduleFullRedraw();
    }
  }

  maybeClearRecordingState(
      tracingSessionWrapper: TracingSessionWrapper,
      newState: RecordingState = RecordingState.TARGET_INFO_DISPLAYED): void {
    if (this.tracingSessionWrapper == tracingSessionWrapper) {
      this.clearRecordingState(newState);
    }
  }

  maybeExecuteTracingSessionCallback(
      tracingSessionWrapper: TracingSessionWrapper, callback: () => void,
      shouldClearRecordingState: boolean, shouldChangeTarget: boolean) {
    if (this.tracingSessionWrapper !== tracingSessionWrapper) {
      return;
    }
    callback();
    if (shouldClearRecordingState) {
      this.clearRecordingState();
    }
    if (shouldChangeTarget) {
      this.onTargetChange();
    }
  }

  getTargetInfo(): TargetInfo|undefined {
    if (!this.target) {
      return undefined;
    }
    return this.target.getInfo();
  }

  selectTarget(selectedTarget?: RecordingTargetV2) {
    // If the selected target is the same as the previous one, we don't need to
    // do anything.
    if (selectedTarget === this.target) {
      return;
    }

    // We assign the new target and redraw the page.
    this.target = selectedTarget;

    if (!this.target) {
      this.state = RecordingState.NO_TARGET;
      globals.rafScheduler.scheduleFullRedraw();
      return;
    }
    this.state = RecordingState.TARGET_SELECTED;
    globals.rafScheduler.scheduleFullRedraw();

    this.tracingSessionWrapper = this.createTracingSessionWrapper(this.target);
    this.tracingSessionWrapper.fetchTargetInfo();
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
    if (this.target && allTargets.includes(this.target)) {
      globals.rafScheduler.scheduleFullRedraw();
      return;
    }
    this.selectTarget(allTargets[0]);
  }

  async onStartRecordingPressed(): Promise<void> {
    location.href = '#!/record/instructions';
    autosaveConfigStore.save(globals.state.recordConfig);

    // The 'Start Recording' button will only be displayed when we have a
    // target, so it's safe to assume the target is defined.
    const target = assertExists(this.target);
    const targetInfo = target.getInfo();
    globals.logging.logEvent(
        'Record Trace', `Record trace (${targetInfo.targetType})`);
    const traceConfig = genTraceConfig(globals.state.recordConfig, targetInfo);

    this.tracingSessionWrapper = this.createTracingSessionWrapper(target);
    this.tracingSessionWrapper.start(traceConfig);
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

  async fetchBufferUsage() {
    if (!this.tracingSessionWrapper) return;

    try {
      this.bufferUsagePercentage =
          await this.tracingSessionWrapper.getTraceBufferUsage();
    } catch (e) {
      if (!(e instanceof RecordingError)) {
        throw e;
      } else if (e.message !== BUFFER_USAGE_INCORRECT_FORMAT) {
        // We ignore tracing buffer errors other than the incorrectly formatted
        // buffer usage one because they are not necessary for the trace to be
        // successfully collected.
        return;
      }
    }
    // We redraw if:
    // 1. We received a correct buffer usage value.
    // 2. We received an incorrectly formatted buffer usage value, so we can
    // query for it again.
    globals.rafScheduler.scheduleFullRedraw();
  }

  initFactories() {
    for (const targetFactory of targetFactoryRegistry.listTargetFactories()) {
      if (targetFactory) {
        targetFactory.setOnTargetChange(this.onTargetChange.bind(this));
      }
    }

    if (targetFactoryRegistry.has(ANDROID_WEBSOCKET_TARGET_FACTORY)) {
      const websocketTargetFactory =
          targetFactoryRegistry.get(ANDROID_WEBSOCKET_TARGET_FACTORY) as
          AndroidWebsocketTargetFactory;
      websocketTargetFactory.tryEstablishWebsocket(ADB_WEBSOCKET_URL);
    }
  }

  private createTracingSessionWrapper(target: RecordingTargetV2):
      TracingSessionWrapper {
    return new TracingSessionWrapper(
        target,
        this.maybeSetState.bind(this),
        this.maybeClearRecordingState.bind(this),
        this.maybeExecuteTracingSessionCallback.bind(this));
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
