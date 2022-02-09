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

import {globals} from '../../frontend/globals';
import {TraceConfig} from '../protos';

import {AdbConnection} from './adb_connection';
import {AdbConnectionOverWebUsb} from './adb_connection_over_webusb';
import {RecordingTargetV2, TracingSession} from './recording_target_v2';
import {TracedTracingSession} from './traced_tracing_session';

export class AndroidWebusbTarget extends RecordingTargetV2 {
  private adbConnection: AdbConnection;

  constructor(private usbDevice: USBDevice) {
    super();
    this.adbConnection = new AdbConnectionOverWebUsb(usbDevice);
  }

  getTargetType() {
    return 'ANDROID';
  }

  getName(): string {
    return 'ANDROID_WEBUSB';
  }

  // TODO: fetch the OS from somewhere
  getTargetOs(): string {
    return '';
  }

  getSerialNumber() {
    return this.usbDevice.serialNumber;
  }

  canStartTracing(): boolean {
    return !globals.state.recordingInProgress &&
        globals.state.recordConfig.mode !== 'LONG_TRACE';
  }

  async createTracingSession(): Promise<TracingSession> {
    const adbStream =
        await this.adbConnection.connectSocket('/dev/socket/traced_consumer');
    const tracingSession = new TracedTracingSession(adbStream);

    const traceConfig: TraceConfig = this.genConfig(globals.state.recordConfig);
    tracingSession.start(traceConfig);
    return tracingSession;
  }
}
