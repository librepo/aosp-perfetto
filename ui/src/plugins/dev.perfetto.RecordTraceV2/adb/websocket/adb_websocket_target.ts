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

import {assertTrue} from '../../../../base/logging';
import {errStatus, okStatus, StatusOr} from '../../../../base/status_or';
import {exists} from '../../../../base/utils';
import {ITraceConfig, ITracingServiceState} from '../../../../protos';
import {ByteStream} from '../../byte_stream';
import {LiveRecordingTarget} from '../../recording_target';
import {ConnectionCheck} from '../../connection_check';
import {TracingSessionListener} from '../../tracing_protocol/tracing_session';
import {AdbTransport} from '../adb_transport';
import {
  AdbTracingSession,
  getTracingServiceState,
} from '../adb_tracing_session';
import {AsyncWebsocket} from './async_websocket';
import {RecordingTransport} from '../../recording_transport';
import {checkAndroidTarget} from '../adb_platform_checks';

export class AdbWebsocketTargetFactory implements RecordingTransport {
  readonly name = 'ADBd + WebSocket';
  readonly description =
    'This option uses the adbd server and can co-exist with other adb-based tools. Requires launching the websocket_bridge on the host.';
  readonly icon = 'lan';
  readonly supportedPlatforms = ['ANDROID'] as const;

  private readonly wsHost = '127.0.0.1:8037';

  *checkConnection(): IterableIterator<ConnectionCheck> {
    const wsUrl = `ws://${this.wsHost}/adb`;
    yield {
      name: 'WebSocket connection',
      status: (async (): Promise<StatusOr<string>> => {
        using sock = await AsyncWebsocket.connect(wsUrl);
        return sock
          ? okStatus('Connected')
          : errStatus(`Cannot connect to  ${wsUrl}`);
      })(),
    };
  }

  async listTargets(): Promise<AdbWebsocketTarget[]> {
    const wsUrl = `ws://${this.wsHost}/adb`;
    const sock = await AsyncWebsocket.connect(wsUrl);
    if (!sock) return [];
    const status = await adbCmdAndWait(sock, 'host:devices-l', true);
    if (!status.ok) return [];
    const devices = new Array<AdbWebsocketTarget>();
    // TODO should this be idempotent and return the same instances over and over?
    for (const line of status.value.trimEnd().split('\n')) {
      const m = line.match(/^(\w+)\s+.*model:([^ ]+)/);
      if (!exists(m)) {
        console.warn('Could not parse ADB device', line);
        continue;
      }
      const serial = m[1];
      const model = m[2];
      devices.push(new AdbWebsocketTarget(wsUrl, serial, model));
    }
    return devices;
  }
}

export class AdbWebsocketTarget implements LiveRecordingTarget {
  readonly kind = 'LIVE_RECORDING';
  readonly platform = 'ANDROID';
  readonly transportType = 'WebSocket';

  private transport?: AdbWebsocketTransport;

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

  *checkConnection(): IterableIterator<ConnectionCheck> {
    const transport = new AdbWebsocketTransport(this.wsUrl, this.serial);
    yield* checkAndroidTarget(transport);
  }

  async connect(): Promise<void> {
    this.transport = new AdbWebsocketTransport(this.wsUrl, this.serial);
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
    const transport = new AdbWebsocketTransport(this.wsUrl, this.serial);
    const ts = new AdbTracingSession(listener);
    ts.start(transport, traceConfig);
  }
}

class AdbWebsocketTransport extends AdbTransport {
  constructor(
    private wsUrl: string,
    private deviceSerial: string,
  ) {
    super();
  }

  async createStream(svc: string): Promise<StatusOr<WebSocketStream>> {
    const sock = await AsyncWebsocket.connect(this.wsUrl);
    if (sock === undefined) {
      return errStatus(`Connection to ${this.wsUrl} failed`);
    }
    const transport = `host:transport:${this.deviceSerial}`;
    let status = await adbCmdAndWait(sock, transport, false);
    if (!status.ok) return status;
    status = await adbCmdAndWait(sock, svc, false);
    if (!status.ok) return status;
    return okStatus(new WebSocketStream(sock.release()));
  }
}

class WebSocketStream extends ByteStream {
  constructor(private sock: WebSocket) {
    super();
    sock.binaryType = 'arraybuffer';
    sock.onclose = () => this.onClose();
    sock.onmessage = async (e: MessageEvent) => {
      assertTrue(e.data instanceof ArrayBuffer);
      this.onData(new Uint8Array(e.data as ArrayBuffer));
    };
  }

  get connected(): boolean {
    return this.sock.readyState === WebSocket.OPEN;
  }

  async write(data: string | Uint8Array): Promise<void> {
    this.sock.send(data);
  }

  close(): void {
    this.sock.close();
  }
}

// The messages read by the adb server have their length prepended in hex.
// This method adds the length at the beginning of the message.
// Example: 'host:track-devices' -> '0012host:track-devices'
// go/codesearch/aosp-android11/system/core/adb/SERVICES.TXT
function prefixWithHexLen(cmd: string) {
  const hdr = cmd.length.toString(16).padStart(4, '0');
  return hdr + cmd;
}

async function adbCmdAndWait(
  ws: AsyncWebsocket,
  cmd: string,
  wantResponse: boolean,
): Promise<StatusOr<string>> {
  ws.send(prefixWithHexLen(cmd));
  const hdr = await ws.waitForString(4);
  if (hdr === 'FAIL' || (hdr === 'OKAY' && wantResponse)) {
    const hexLen = await ws.waitForString(4);
    const len = parseInt(hexLen, 16);
    assertTrue(!isNaN(len));
    const payload = await ws.waitForString(len);
    if (hdr === 'OKAY') {
      return okStatus(payload);
    } else {
      return errStatus(payload);
    }
  } else if (hdr === 'OKAY') {
    return okStatus('');
  } else {
    return errStatus(`ADB protocol error, hdr ${hdr}`);
  }
}
