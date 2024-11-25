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

import {errStatus, okStatus, StatusOr} from '../../../base/status_or';
import {
  ITraceConfig,
  ITracingServiceState,
  QueryServiceStateRequest,
} from '../../../protos';
import {RecordingTarget} from '../recording_target';
import {PreflightCheck} from '../connection_check';
import {AsyncWebsocket} from '../websocket/async_websocket';
import {disposeWebsocket} from '../websocket/websocket_utils';
import {ConsumerIpcTracingSession} from '../tracing_protocol/consumer_ipc_tracing_session';
import {WebSocketStream} from '../websocket/websocket_stream';
import {TracingProtocol} from '../tracing_protocol/tracing_protocol';
import {exists} from '../../../base/utils';

export class TracedWebsocketTarget implements RecordingTarget {
  readonly kind = 'LIVE_RECORDING';
  readonly platform = 'LINUX';
  readonly transportType = 'WebSocket';
  private sock?: WebSocket;

  /**
   * @param wsUrl 'ws://127.0.0.1:8037/traced'
   */
  constructor(readonly wsUrl: string) {}

  get name(): string {
    return this.wsUrl;
  }

  get connected(): boolean {
    return this.sock?.readyState === WebSocket.OPEN;
  }

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    yield {
      name: 'WebSocket connection',
      status: (async (): Promise<StatusOr<string>> => {
        const status = await this.connectIfNeeded();
        if (!status.ok) return status;
        return okStatus('Connected');
      })(),
    };
    if (!this.connected) return;
    yield {
      name: 'Traced service',
      status: (async (): Promise<StatusOr<string>> => {
        const status = await this.getServiceState();
        if (!status.ok) return status;
        return okStatus(status.value.tracingServiceVersion ?? 'N/A');
      })(),
    };
  }

  private async connectIfNeeded(): Promise<StatusOr<WebSocket>> {
    const sock = await AsyncWebsocket.connect(this.wsUrl);
    if (sock === undefined) {
      return errStatus(`Connection to ${this.wsUrl} failed`);
    }
    this.sock = sock.release();
    return okStatus(this.sock);
  }

  disconnect(): void {
    if (this.sock === undefined) return;
    disposeWebsocket(this.sock); // TODO dispos
    this.sock = undefined;
  }

  async getServiceState(): Promise<StatusOr<ITracingServiceState>> {
    const ipcStatus = await this.createConsumerIpcChannel();
    if (!ipcStatus.ok) return ipcStatus;
    const consumerIpc = ipcStatus.value;
    const req = new QueryServiceStateRequest({});
    const resp = await consumerIpc.invoke('QueryServiceState', req);
    if (!exists(resp.serviceState)) {
      return errStatus('Failed to decode QueryServiceStateResponse');
    }
    return okStatus(resp.serviceState);
  }

  async startTracing(
    traceConfig: ITraceConfig,
  ): Promise<StatusOr<ConsumerIpcTracingSession>> {
    const ipcStatus = await this.createConsumerIpcChannel();
    if (!ipcStatus.ok) return ipcStatus;
    const consumerIpc = ipcStatus.value;
    const session = new ConsumerIpcTracingSession(consumerIpc, traceConfig);
    return okStatus(session);
  }

  private async createConsumerIpcChannel(): Promise<StatusOr<TracingProtocol>> {
    const wsStatus = await this.connectIfNeeded();
    if (!wsStatus.ok) return wsStatus;
    const stream = new WebSocketStream(wsStatus.value);
    const consumerIpc = await TracingProtocol.create(stream);
    return okStatus(consumerIpc);
  }
}
