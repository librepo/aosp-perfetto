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

import {errStatus, okStatus, StatusOr} from '../../../../base/status_or';
import {ITraceConfig, ITracingServiceState} from '../../../../protos';
import {LiveRecordingTarget} from '../../recording_target';
import {PreflightCheck} from '../../connection_check';
import {TracingSessionListener} from '../../tracing_protocol/tracing_session';
import {
  AdbTracingSession,
  getTracingServiceState,
} from '../adb_tracing_session';
import {checkAndroidTarget} from '../adb_platform_checks';
import {AdbWebsocketDevice} from './adb_websocket_device';

export class AdbWebsocketTarget implements LiveRecordingTarget {
  readonly kind = 'LIVE_RECORDING';
  readonly platform = 'ANDROID';
  readonly transportType = 'WebSocket';

  private adbDevice?: AdbWebsocketDevice;

  constructor(
    private wsUrl: string,
    private serial: string,
    private model: string,
  ) {}

  get name(): string {
    return `${this.model} [${this.serial}]`;
  }

  get connected(): boolean {
    return Boolean(this.adbDevice?.connected);
  }

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    yield {
      name: 'Checking WebSocket connection',
      status: (async (): Promise<StatusOr<string>> => {
        const status = await this.connectIfNeeded();
        if (!status.ok) return status;
        return okStatus('connected');
      })(),
    };
    if (this.adbDevice === undefined) return;
    yield* checkAndroidTarget(this.adbDevice);
  }

  private async connectIfNeeded(): Promise<StatusOr<AdbWebsocketDevice>> {
    const status = await AdbWebsocketDevice.connect(this.wsUrl, this.serial);
    if (!status.ok) return status;
    this.adbDevice = status.value;
    return okStatus(this.adbDevice);
  }

  disconnect(): void {
    // There isn't much to do in this case. If the device is disconnected,
    // the per-stream sockets will be naturally closed by adb. In turn,
    // websocket_bridge will propagate that as a closure of the per-stream
    // WebSockets.
    if (this.adbDevice === undefined) return;
    this.adbDevice.close();
    this.adbDevice = undefined;
  }

  async getServiceState(): Promise<StatusOr<ITracingServiceState>> {
    if (this.adbDevice === undefined) {
      return errStatus('WebSocket transport disconnected');
    }
    return getTracingServiceState(this.adbDevice);
  }

  async startTracing(
    traceConfig: ITraceConfig,
    listener: TracingSessionListener,
  ): Promise<void> {
    const status = await this.connectIfNeeded();
    if (!status.ok) return; // TODO propagate failure.
    const adbDevice = status.value;
    const ts = new AdbTracingSession(listener);
    ts.start(adbDevice, traceConfig);
  }
}
