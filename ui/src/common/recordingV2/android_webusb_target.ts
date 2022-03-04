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
import {TraceConfig} from '../protos';

import {AdbConnectionOverWebUsb} from './adb_connection_over_webusb';
import {
  RecordingTargetV2,
  TracingSession,
  TracingSessionListener
} from './recording_interfaces_v2';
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

  async disconnect() {
    await this.adbConnection.disconnect();
  }

  async createTracingSession(
      traceConfig: TraceConfig,
      tracingSessionListener: TracingSessionListener): Promise<TracingSession> {
    this.adbConnection.onStatus = tracingSessionListener.onStatus;
    this.adbConnection.onDisconnect = tracingSessionListener.onDisconnect;
    const adbStream =
        await this.adbConnection.connectSocket('/dev/socket/traced_consumer');

    const tracingSession = new TracedTracingSession(
        adbStream,
        tracingSessionListener.onTraceFinished,
        tracingSessionListener.onStatus,
        tracingSessionListener.onError);
    await tracingSession.initConnection();
    tracingSession.start(traceConfig);
    return tracingSession;
  }
}
