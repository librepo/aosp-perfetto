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
import {AdbUsbInterface} from './adb_webusb_utils';
import {errStatus, okStatus, StatusOr} from '../../../../base/status_or';
import {checkAndroidTarget} from '../adb_platform_checks';

export class AdbWebusbTarget implements LiveRecordingTarget {
  private adbDevice?: AdbWebusbDevice;
  readonly kind = 'LIVE_RECORDING';
  readonly platform = 'ANDROID';
  readonly transportType = 'WebUSB';

  constructor(
    private usbiface: AdbUsbInterface,
    private adbKeyMgr: AdbKeyManager,
  ) {}

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    yield {
      name: 'Checking WebUSB connection',
      status: (async (): Promise<StatusOr<string>> => {
        const status = await this.connectIfNeeded();
        if (!status.ok) return status;
        return okStatus('connected');
      })(),
    };
    if (this.adbDevice === undefined) return;
    yield* checkAndroidTarget(this.adbDevice);
  }

  async connectIfNeeded(): Promise<StatusOr<AdbWebusbDevice>> {
    // TODO here check if connection closed . who closes the connection?
    if (this.adbDevice !== undefined) {
      return okStatus(this.adbDevice);
    }
    const status = await AdbWebusbDevice.connect(
      this.usbiface.dev,
      this.adbKeyMgr,
    );
    if (!status.ok) return status;
    this.adbDevice = status.value;
    return okStatus(this.adbDevice);
  }

  get connected(): boolean {
    return this.adbDevice !== undefined && this.adbDevice.connected;
  }

  get name(): string {
    const dev = this.usbiface.dev;
    return `${dev.productName} [${dev.serialNumber}]`;
  }

  async getServiceState(): Promise<StatusOr<ITracingServiceState>> {
    if (this.adbDevice === undefined) {
      return errStatus('WebUSB transport disconnected');
    }
    return getTracingServiceState(this.adbDevice);
  }

  async startTracing(
    traceConfig: ITraceConfig,
    listener: TracingSessionListener,
  ) {
    if (this.adbDevice === undefined) {
      throw new Error('Transport not connected'); // DNS
    }
    const ts = new AdbTracingSession(listener);
    if (this.adbDevice !== undefined) {
      await ts.start(this.adbDevice, traceConfig);
    } else {
      ts.fail('ADB-over-WebUSB transport not connected');
    }
  }

  disconnect(): void {
    this.adbDevice?.close();
    this.adbDevice = undefined;
  }
}
