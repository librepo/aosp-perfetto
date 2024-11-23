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

import {errStatus, StatusOr} from '../../../../base/status_or';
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

  private transport?: AdbWebsocketDevice;

  constructor(
    private wsUrl: string,
    private serial: string,
    private model: string,
  ) {}

  get name(): string {
    return `${this.model} [${this.serial}]`;
  }

  get connected(): boolean {
    // TODO here.
    return this.transport !== undefined;
  }

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    const transport = new AdbWebsocketDevice(this.wsUrl, this.serial);
    yield* checkAndroidTarget(transport);
  }

  async connect(): Promise<void> {
    this.transport = new AdbWebsocketDevice(this.wsUrl, this.serial);
  }

  async getServiceState(): Promise<StatusOr<ITracingServiceState>> {
    if (this.transport === undefined) {
      return errStatus('WebSocket transport disconnected');
    }
    return getTracingServiceState(this.transport);
  }

  startTracing(
    traceConfig: ITraceConfig,
    listener: TracingSessionListener,
  ): void {
    const transport = new AdbWebsocketDevice(this.wsUrl, this.serial);
    const ts = new AdbTracingSession(listener);
    ts.start(transport, traceConfig);
  }
}
