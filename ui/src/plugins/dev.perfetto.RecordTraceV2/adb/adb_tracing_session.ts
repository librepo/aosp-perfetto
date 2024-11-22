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

import {
  EnableTracingRequest,
  ReadBuffersRequest,
  TraceConfig,
} from '../../../protos';
import {AdbTransport} from '../adb/adb_connection';
import {TracingProtocol} from '../tracing_protocol/tracing_protocol';
import {TracingSessionListener} from '../tracing_protocol/tracing_session';

/**
 * This class handles the lifecycle of a tracing session.
 * It's based on top of AdbTransport, which can be either a AdbWebusbTransport
 * or a AdbWebsocketTransport.
 */
export class AdbTracingSession {
  private consumerPort?: TracingProtocol;

  constructor(private listener: TracingSessionListener) {}

  async start(transport: AdbTransport, traceConfig: TraceConfig) {
    const sock = '/dev/socket/traced_consumer';
    const status = await transport.createStream(`localfilesystem:${sock}`);
    if (!status.ok) {
      this.fail(`Failed to connect to ${sock}: ${status.error}`);
      return;
    }
    const stream = status.value;
    this.consumerPort = await TracingProtocol.create(stream);
    const req = new EnableTracingRequest({traceConfig});
    const resp = await this.consumerPort.invoke('EnableTracing', req);
    this.onTraceStopped(resp.error);
  }

  private onTraceStopped(error: string) {
    if (error !== '') {
      this.fail('Tracing session failed: ' + error);
      return;
    }

    if (this.consumerPort === undefined) {
      return; // Spurious event after we failed.
    }

    // If the trace reached the end, read back the data.
    this.listener.onSessionLog(`Tracing session ended`);
    const rbreq = new ReadBuffersRequest({});
    const stream = this.consumerPort.invokeStreaming('ReadBuffers', rbreq);
    stream.onTraceData = this.onTraceData.bind(this);
  }

  private onTraceData(packets: Uint8Array, hasMore: boolean) {
    this.listener.onTraceData(packets);
    if (hasMore) return;

    this.consumerPort?.close();
    this.listener.onSessionEnd();
  }

  fail(error: string) {
    this.listener.onSessionLog(error);
    this.listener.onSessionEnd();
    this.consumerPort?.close();
    this.consumerPort = undefined;
  }
}
