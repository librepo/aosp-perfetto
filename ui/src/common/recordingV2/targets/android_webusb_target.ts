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

import {_TextDecoder} from 'custom_utils';

import {assertExists} from '../../../base/logging';
import {AdbConnectionOverWebusb} from '../adb_connection_over_webusb';
import {
  RecordingTargetV2,
  TargetInfo,
  TracingSession,
  TracingSessionListener
} from '../recording_interfaces_v2';
import {TracedTracingSession} from '../traced_tracing_session';

const textDecoder = new _TextDecoder();

export class AndroidWebusbTarget implements RecordingTargetV2 {
  private adbConnection: AdbConnectionOverWebusb;
  private osMajorVersion?: number;

  constructor(private device: USBDevice) {
    this.adbConnection = new AdbConnectionOverWebusb(device);
    this.fetchOsVersion();
  }

  getInfo(): TargetInfo {
    const name = assertExists(this.device.productName) + ' ' +
        assertExists(this.device.serialNumber) + ' WebUsb';
    // We show a default OS version until we fetch the build version from the
    // device.
    return {
      targetType: 'ANDROID',
      osMajorVersion: this.osMajorVersion || 8,
      name
    };
  }

  // This is called when a usb USBConnectionEvent of type 'disconnect' event is
  // emitted. This event is emitted when the USB connection is lost(example:
  // when the user unplugged the connecting cable).
  async disconnect(disconnectMessage?: string): Promise<void> {
    await this.adbConnection.disconnect(disconnectMessage);
  }

  async createTracingSession(tracingSessionListener: TracingSessionListener):
      Promise<TracingSession> {
    this.adbConnection.onStatus = tracingSessionListener.onStatus;
    this.adbConnection.onDisconnect = tracingSessionListener.onDisconnect;
    const adbStream =
        await this.adbConnection.connectSocket('/dev/socket/traced_consumer');

    const tracingSession =
        new TracedTracingSession(adbStream, tracingSessionListener);
    await tracingSession.initConnection();
    return tracingSession;
  }

  async fetchOsVersion(): Promise<void> {
    const adbStream =
        await this.adbConnection.shell('getprop ro.build.version.release');
    adbStream.onStreamData = (data) => {
      const fullVersion: string = textDecoder.decode(data);
      this.osMajorVersion = Number(fullVersion.split('.')[0]);
      adbStream.close();
    };
  }
}
