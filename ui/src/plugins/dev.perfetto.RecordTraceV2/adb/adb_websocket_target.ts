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

import {defer, Deferred} from '../../../base/deferred';
import {ResizableArrayBuffer} from '../../../base/resizable_array_buffer';
import {utf8Decode} from '../../../base/string_utils';
import {assertTrue} from '../../../base/logging';
import {ByteStream} from '../byte_stream';
import {AdbTransport} from './adb_connection';
import {errStatus, okStatus, StatusOr} from '../../../base/status_or';
import {LiveRecordingTarget} from '../recording_target';
import {TraceConfig} from '../../../protos';
import {TracingSessionListener} from '../tracing_protocol/tracing_session';
import {exists} from '../../../base/utils';
import {AdbTracingSession} from './adb_tracing_session';

export class AdbWebsocketTargetFactory {
  private readonly wsHost = '127.0.0.1:8037';

  async listTargets(): Promise<AdbWebsocketTarget[]> {
    const wsUrl = `ws://${this.wsHost}/adb`;
    const sock = new AsyncWebsocket(wsUrl);
    const connected = await sock.waitForConnect();
    if (!connected) return [];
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

  async connectNewTarget(): Promise<undefined> {}
}

export class AdbWebsocketTarget implements LiveRecordingTarget {
  readonly kind = 'LIVE_RECORDING';
  readonly os = 'ANDROID';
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

  async connect(): Promise<void> {
    this.transport = new AdbWebsocketTransport(this.wsUrl, this.serial);
  }

  startTracing(
    traceConfig: TraceConfig,
    listener: TracingSessionListener,
  ): void {
    const transport = new AdbWebsocketTransport(this.wsUrl, this.serial);
    const ts = new AdbTracingSession(listener);
    ts.start(transport, traceConfig);
  }
}

export class AdbWebsocketTransport implements AdbTransport {
  constructor(
    private wsUrl: string,
    private deviceSerial: string,
  ) {}

  async createStream(svc: string): Promise<StatusOr<WebSocketStream>> {
    const sock = new AsyncWebsocket(this.wsUrl);
    const connected = await sock.waitForConnect();
    if (!connected) return errStatus(`Connection to ${this.wsUrl} failed`);
    const transport = `host:transport:${this.deviceSerial}`;
    let status = await adbCmdAndWait(sock, transport, false);
    if (!status.ok) return status;
    status = await adbCmdAndWait(sock, svc, false);
    if (!status.ok) return status;
    return okStatus(new WebSocketStream(sock.release()));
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

// A wrapper around WebSocket which plays nicely with promises.
class AsyncWebsocket {
  private sock: WebSocket;
  private connectPromise = defer<boolean>();
  private connectPromiseResolved = false;
  private rxBuf = new ResizableArrayBuffer(128);
  private rxBufRead = 0;
  private rxPromise?: Deferred<Uint8Array>;
  private rxPromiseBytes = 0;

  constructor(url: string) {
    this.sock = new WebSocket(url);
    const rs = this.sock.readyState;
    if (rs === WebSocket.CLOSED || rs === WebSocket.CLOSED) {
      this.resolveConnectPromise(false);
      return;
    }
    this.sock.onopen = () => this.resolveConnectPromise(true);
    this.sock.onclose = () => this.resolveConnectPromise(false);
    this.sock.onmessage = this.onSocketMessage.bind(this);
  }

  release(): WebSocket {
    assertTrue(this.rxBufRead === this.rxBuf.size);
    this.sock.onmessage = null;
    this.sock.onopen = null;
    this.sock.onclose = null;
    this.sock.onerror = null;
    return this.sock;
  }

  send(data: string | ArrayBufferLike) {
    this.sock.send(data);
  }

  waitForConnect(): Promise<boolean> {
    return this.connectPromise;
  }

  waitForData(numBytes: number): Promise<Uint8Array> {
    if (this.rxPromise !== undefined) {
      throw new Error('Another unresolved waitForData() is pending already');
    }
    const rxPromise = defer<Uint8Array>();
    this.rxPromise = rxPromise;
    this.rxPromiseBytes = numBytes;
    this.resolveRxPromiseIfEnoughDataAvail();
    return rxPromise;
  }

  async waitForString(numBytes: number): Promise<string> {
    const data = await this.waitForData(numBytes);
    assertTrue(data.length === numBytes);
    return utf8Decode(data);
  }

  private async onSocketMessage(e: MessageEvent) {
    assertTrue(e.data instanceof Blob);
    const buf = new Uint8Array(await (e.data as Blob).arrayBuffer());
    this.rxBuf.append(buf);
    this.resolveRxPromiseIfEnoughDataAvail();
  }

  private resolveRxPromiseIfEnoughDataAvail() {
    if (this.rxPromise === undefined) return; // Nobody is waiting any data.
    assertTrue(this.rxPromiseBytes > 0);
    const bytesWanted = this.rxPromiseBytes;
    const bytesAvail = this.rxBuf.size - this.rxBufRead;
    if (bytesWanted > bytesAvail) return; // Not enough data.
    const buf = this.rxBuf
      .get()
      .slice(this.rxBufRead, this.rxBufRead + this.rxPromiseBytes);
    assertTrue(buf.length === bytesWanted);
    this.rxBufRead += bytesWanted;

    const rxPromise = this.rxPromise;
    this.rxPromise = undefined;
    this.rxPromiseBytes = 0;
    rxPromise.resolve(buf);
  }

  private resolveConnectPromise(connected: boolean) {
    if (this.connectPromiseResolved) return;
    this.connectPromiseResolved = true;
    this.connectPromise.resolve(connected);
  }
}

class WebSocketStream extends ByteStream {
  constructor(private sock: WebSocket) {
    super();
    sock.onclose = () => this.onClose();
    sock.onmessage = async (e: MessageEvent) => {
      assertTrue(e.data instanceof Blob);
      const data = new Uint8Array(await (e.data as Blob).arrayBuffer());
      this.onData(data);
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
