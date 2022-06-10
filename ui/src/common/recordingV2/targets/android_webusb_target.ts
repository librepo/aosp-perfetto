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

import {assertExists} from '../../../base/logging';
import {VERSION} from '../../../gen/perfetto_version';
import {AdbConnectionOverWebusb} from '../adb_connection_over_webusb';
import {AndroidBinaryUploader} from '../android_binary_uploader';
import {AdbKeyManager} from '../auth/adb_key_manager';
import {showRecordingModal} from '../recording_error_handling';
import {
  OnTargetInfoUpdate,
  RecordingTargetV2,
  TargetInfo,
  TracingSession,
  TracingSessionListener,
} from '../recording_interfaces_v2';
import {TracedTracingSession} from '../traced_tracing_session';

export class AndroidWebusbTarget implements RecordingTargetV2 {
  onTargetInfoUpdate?: OnTargetInfoUpdate;
  private adbConnection: AdbConnectionOverWebusb;
  private androidApiLevel?: number;
  private androidBinaryUploader = new AndroidBinaryUploader();

  constructor(private device: USBDevice, keyManager: AdbKeyManager) {
    this.adbConnection = new AdbConnectionOverWebusb(device, keyManager);
    this.fetchOsVersion();
  }

  getInfo(): TargetInfo {
    const name = assertExists(this.device.productName) + ' ' +
        assertExists(this.device.serialNumber) + ' WebUsb';
    // We show a default OS version until we fetch the build version from the
    // device.
    return {
      targetType: 'ANDROID',
      androidApiLevel: this.androidApiLevel || 'UNKNOWN',
      name,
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
    const showRecordingMessage = (message?: string) => {
      if (message) {
        showRecordingModal(message);
      }
    };
    this.adbConnection.onDisconnect = showRecordingMessage;
    this.adbConnection.onStatus = showRecordingMessage;
    const version = await this.adbConnection.shellAndGetOutput(
        'getprop ro.build.version.sdk');
    this.androidApiLevel = Number(version);
    if (this.onTargetInfoUpdate) {
      this.onTargetInfoUpdate();
    }

    // For older OS versions we push the Tracebox binary
    if (this.androidApiLevel < 29) {
      await this.pushTracebox();
    }
    await this.queryServiceState();
  }

  async pushTracebox() {
    const arch = await this.fetchArchitecture();
    const shortVersion = VERSION.split('-')[0];
    const traceboxBin =
        await (
            await fetch(
                `https://commondatastorage.googleapis.com/perfetto-luci-artifacts/${
                    shortVersion}/${arch}/tracebox`))
            .arrayBuffer();
    const adbStream = await this.adbConnection.pushBinary();
    await this.androidBinaryUploader.pushBinary(
        adbStream, new Uint8Array(traceboxBin), '/data/local/tmp/tracebox');
  }

  async fetchArchitecture() {
    const abiList = await this.adbConnection.shellAndGetOutput(
        'getprop ro.vendor.product.cpu.abilist');
    // If multiple ABIs are allowed, the 64bit ones should have higher priority.
    if (abiList.includes('arm64-v8a')) {
      return 'android-arm64';
    } else if (abiList.includes('x86')) {
      return 'android-x86';
    } else if (abiList.includes('armeabi-v7a') || abiList.includes('armeabi')) {
      return 'android-arm';
    } else if (abiList.includes('x86_64')) {
      return 'android-x64';
    }
    // Most devices have arm64 architectures, so we should return this if
    // nothing else is found.
    return 'android-arm64';
  }

  async queryServiceState() {
    const qssStream =
        await this.adbConnection.connectSocket('/dev/socket/traced_consumer');
    // dummy tracingSessionListener
    const tracingSessionListener = {
      onTraceData: () => {},
      onStatus: () => {},
      onDisconnect: () => {},
      onError: () => {},
    } as TracingSessionListener;
    const tracingSession =
        new TracedTracingSession(qssStream, tracingSessionListener);
    await tracingSession.initConnection();
    tracingSession.queryServiceState();
  }
}
