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

import protos from '../../../protos';
import {errResult, okResult, Result} from '../../../base/result';
import {RecordingTarget} from '../recording_target';
import {PreflightCheck} from '../connection_check';
import {AsyncWebsocket} from '../websocket/async_websocket';
import {
  disposeWebsocket,
  websocketInstructions,
} from '../websocket/websocket_utils';
import {ConsumerIpcTracingSession} from '../tracing_protocol/consumer_ipc_tracing_session';
import {WebSocketStream} from '../websocket/websocket_stream';
import {TracingProtocol} from '../tracing_protocol/tracing_protocol';
import {exists} from '../../../base/utils';
import {AsyncLazy} from '../../../base/async_lazy';

export class TracedWebsocketTarget implements RecordingTarget {
  readonly kind = 'LIVE_RECORDING';
  readonly platform = 'LINUX';
  readonly transportType = 'WebSocket';
  private sock = new AsyncLazy<WebSocket>();

  /**
   * @param wsUrl 'ws://127.0.0.1:8037/traced'
   */
  constructor(readonly wsUrl: string) {}

  get id(): string {
    return this.wsUrl;
  }

  get name(): string {
    return this.wsUrl;
  }

  get connected(): boolean {
    return this.sock.value?.readyState === WebSocket.OPEN;
  }

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
    yield {
      name: 'WebSocket connection',
      status: (async (): Promise<Result<string>> => {
        const status = await this.connectIfNeeded();
        if (!status.ok) return status;
        return okResult('Connected');
      })(),
    };
    if (!this.connected) return;
    let svcStatus: Result<protos.ITracingServiceState> | undefined;
    yield {
      name: 'Traced version',
      status: (async (): Promise<Result<string>> => {
        svcStatus = await this.getServiceState();
        if (!svcStatus.ok) return svcStatus;
        return okResult(svcStatus.value.tracingServiceVersion ?? 'N/A');
      })(),
    };
    if (svcStatus === undefined) return;
    yield {
      name: 'Traced state',
      status: (async (): Promise<Result<string>> => {
        if (!svcStatus.ok) return svcStatus;
        const tss = svcStatus.value;
        return okResult(
          `#producers: ${tss.producers?.length ?? 'N/A'}, ` +
            `#datasources: ${tss.dataSources?.length ?? 'N/A'}, ` +
            `#sessions: ${tss.numSessionsStarted ?? 'N/A'}`,
        );
      })(),
    };
  }

  private async connectIfNeeded(): Promise<Result<WebSocket>> {
    return this.sock.getOrCreate(async (): Promise<Result<WebSocket>> => {
      const maybeSock = await AsyncWebsocket.connect(this.wsUrl);
      return maybeSock !== undefined
        ? okResult(maybeSock.release())
        : errResult(
            `Failed to connect ${this.wsUrl}. ${websocketInstructions()}`,
          );
    });
  }

  disconnect(): void {
    if (this.sock.value !== undefined) {
      disposeWebsocket(this.sock.value);
    }
    this.sock.reset();
  }

  async getServiceState(): Promise<Result<protos.ITracingServiceState>> {
    const ipcStatus = await this.createConsumerIpcChannel();
    if (!ipcStatus.ok) return ipcStatus;
    const consumerIpc = ipcStatus.value;
    const req = new protos.QueryServiceStateRequest({});
    const resp = await consumerIpc.invoke('QueryServiceState', req);
    if (!exists(resp.serviceState)) {
      return errResult('Failed to decode QueryServiceStateResponse');
    }
    return okResult(resp.serviceState);
  }

  async startTracing(
    traceConfig: protos.ITraceConfig,
  ): Promise<Result<ConsumerIpcTracingSession>> {
    const ipcStatus = await this.createConsumerIpcChannel();
    if (!ipcStatus.ok) return ipcStatus;
    const consumerIpc = ipcStatus.value;
    const session = new ConsumerIpcTracingSession(consumerIpc, traceConfig);
    return okResult(session);
  }

  private async createConsumerIpcChannel(): Promise<Result<TracingProtocol>> {
    const wsStatus = await this.connectIfNeeded();
    if (!wsStatus.ok) return wsStatus;
    const stream = new WebSocketStream(wsStatus.value);
    const consumerIpc = await TracingProtocol.create(stream);
    return okResult(consumerIpc);
  }
}
