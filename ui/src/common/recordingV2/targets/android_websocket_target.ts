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

import {AdbConnectionOverWebsocket} from '../adb_connection_over_websocket';
import {
  ProbeConfiguration,
  RecordingProbe,
  RecordingTargetV2,
  TargetInfo,
  TracingSession,
  TracingSessionListener,
} from '../recording_interfaces_v2';
import {TracedTracingSession} from '../traced_tracing_session';

export class AndroidWebsocketTarget implements RecordingTargetV2 {
  private adbConnection: AdbConnectionOverWebsocket;
  // TODO(octaviant): maybe create an abstract class to move common logic
  // between AndroidWebusbTarget and AndroidWebsocketTarget.
  private probes = new Map<RecordingProbe, ProbeConfiguration>([
    ['CPU', {}],
    ['GPU', {}],
    ['POWER', {}],
    ['MEMORY', {}],
    ['ANDROID', {}],
    ['ADVANCED', {}],
  ]);
  // TODO(octaviant): add 'CHROME' probes for Android after merging the Chrome
  // UI changes.

  constructor(private serialNumber: string, websocketUrl: string) {
    this.adbConnection =
        new AdbConnectionOverWebsocket(serialNumber, websocketUrl);
  }

  getInfo(): TargetInfo {
    return {
      targetType: 'ANDROID',
      // TODO(octaviant): fetch the OS from the adb connection
      // once aosp/2127460 is in
      dynamicTargetInfo: undefined,
      name: this.serialNumber + ' WebSocket',
      probes: this.probes,
    };
  }

  // This is called when the websocket url changes and we need to disconnect
  // the targets connected to the old URL.
  disconnect(): void {
    this.adbConnection.disconnect();
  }

  async createTracingSession(tracingSessionListener: TracingSessionListener):
      Promise<TracingSession> {
    this.adbConnection.onDisconnect = tracingSessionListener.onDisconnect;
    const adbStream =
        await this.adbConnection.connectSocket('/dev/socket/traced_consumer');

    const tracingSession =
        new TracedTracingSession(adbStream, tracingSessionListener);
    await tracingSession.initConnection();
    return tracingSession;
  }
}
