// Copyright (C) 2024 The Android Open Source Project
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

import {exists} from '../../../../base/utils';
import {ITraceConfig, ITracingServiceState} from '../../../../protos';
import {LiveRecordingTarget} from '../../recording_target';
import {PreflightCheck} from '../../connection_check';
import {TracingSessionListener} from '../../tracing_protocol/tracing_session';
import {AdbKeyManager} from './adb_key_manager';
import {
  AdbTracingSession,
  getTracingServiceState,
} from '../adb_tracing_session';
import {AdbWebusbDevice} from './adb_webusb_device';
import {UsbInterface} from './adb_webusb_utils';
import {errStatus, okStatus, StatusOr} from '../../../../base/status_or';
import {checkAndroidTarget} from '../adb_platform_checks';

export class AdbWebusbTarget implements LiveRecordingTarget {
  private transport?: AdbWebusbDevice;
  readonly kind = 'LIVE_RECORDING';
  readonly platform = 'ANDROID';
  readonly transportType = 'WebUSB';

  constructor(
    private usbiface: UsbInterface,
    private adbKeyMgr: AdbKeyManager,
  ) {}

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    yield {
      name: 'Checking WebUSB connection',
      status: (async (): Promise<StatusOr<string>> => {
        await this.connect();
        return exists(this.transport)
          ? okStatus('Connected')
          : errStatus('Not connected');
      })(),
    };
    if (this.transport === undefined) return;
    yield* checkAndroidTarget(this.transport);
  }

  async connect(): Promise<void> {
    this.transport = await AdbWebusbDevice.connect(
      this.usbiface.dev,
      this.adbKeyMgr,
    );
  }

  get connected(): boolean {
    return this.transport !== undefined && this.transport.connected;
  }

  get name(): string {
    const dev = this.usbiface.dev;
    return `${dev.productName} [${dev.serialNumber}]`;
  }

  async getServiceState(): Promise<StatusOr<ITracingServiceState>> {
    if (this.transport === undefined) {
      return errStatus('WebUSB transport disconnected');
    }
    return getTracingServiceState(this.transport);
  }

  async startTracing(
    traceConfig: ITraceConfig,
    listener: TracingSessionListener,
  ) {
    if (this.transport === undefined) throw new Error('TODO HERE DNS'); // DNS
    const ts = new AdbTracingSession(listener);
    if (this.transport !== undefined) {
      await ts.start(this.transport, traceConfig);
    } else {
      ts.fail('ADB-over-WebUSB transport not connected');
    }
  }
}
