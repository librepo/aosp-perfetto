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

import {defer, Deferred} from '../../base/deferred';
import {assertExists} from '../../base/logging';
import {TraceConfig} from '../protos';

import {AdbConnectionOverWebUsb} from './adb_connection_over_webusb';
import {
  OnDisconnectCallback,
  OnMessageCallback,
  OnTraceFinishedCallback,
  RecordingTargetV2,
  TracingSession
} from './recording_target_v2';
import {TracedTracingSession} from './traced_tracing_session';

export class AndroidWebusbTarget extends RecordingTargetV2 {
  private adbConnection;

  constructor(private device: USBDevice) {
    super();
    this.adbConnection = new AdbConnectionOverWebUsb(device);
  }

  getTargetType() {
    return 'ANDROID';
  }

  getName(): string {
    return assertExists(this.device.productName) + ' ' +
        assertExists(this.device.serialNumber);
  }

  // TODO(octaviant): fetch the OS from the adb connection
  getTargetOs(): string {
    return 'Q';
  }

  getSerialNumber() {
    return assertExists(this.device.serialNumber);
  }

  async disconnect() {
    await this.adbConnection.disconnect();
  }

  createTracingSession(
      traceConfig: TraceConfig, onTraceFinished: OnTraceFinishedCallback,
      onStatus: OnMessageCallback, onDisconnect: OnDisconnectCallback,
      onError: OnMessageCallback): Deferred<TracingSession> {
    const deferredTracingSession = defer<TracingSession>();
    this.instantiateTracingSession(
        deferredTracingSession,
        traceConfig,
        onTraceFinished,
        onStatus,
        onDisconnect,
        onError);
    return deferredTracingSession;
  }

  async instantiateTracingSession(
      deferredTracingSession: Deferred<TracingSession>,
      traceConfig: TraceConfig, onTraceFinished: OnTraceFinishedCallback,
      onStatus: OnMessageCallback, onDisconnect: OnDisconnectCallback,
      onError: OnMessageCallback) {
    this.adbConnection.onStatus = onStatus;
    this.adbConnection.onDisconnect = onDisconnect;
    const adbStream =
        await this.adbConnection.connectSocket('/dev/socket/traced_consumer');
    const tracingSession =
        new TracedTracingSession(adbStream, onTraceFinished, onStatus, onError);
    await tracingSession.initConnection();
    tracingSession.start(traceConfig);
    deferredTracingSession.resolve(tracingSession);
    await deferredTracingSession;
  }
}
