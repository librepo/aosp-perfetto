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

import {Result, errResult, okResult} from '../../../../base/result';
import {WebSocketStream} from '../../websocket/websocket_stream';
import {AdbDevice} from '../adb_device';
import {adbCmdAndWait} from './adb_websocket_utils';
import {AsyncWebsocket} from '../../websocket/async_websocket';

/**
 * This class implements the state machine required to communicate with an ADB
 * device over WebSocket using the perfetto websocket_bridge.
 * It takes a websocket url as input (which behind the scenes is a plain
 * bridge to adbd on 127.0.0.1:5037) and a device serial and returns an
 * object suitable to run shell commands and create streams on it.
 */
export class AdbWebsocketDevice extends AdbDevice {
  private constructor(
    private wsUrl: string,
    private deviceSerial: string,
    // This socket is only used to tell if we are still connected or not.
    // Each stream creates a new websocket.
    private transportSock: AsyncWebsocket,
  ) {
    super();
  }

  static async connect(
    wsUrl: string,
    deviceSerial: string,
  ): Promise<Result<AdbWebsocketDevice>> {
    const status = await this.connectToTransport(wsUrl, deviceSerial);
    if (!status.ok) return status;
    const sock = status.value;
    return okResult(new AdbWebsocketDevice(wsUrl, deviceSerial, sock));
  }

  private static async connectToTransport(
    wsUrl: string,
    deviceSerial: string,
  ): Promise<Result<AsyncWebsocket>> {
    const sock = await AsyncWebsocket.connect(wsUrl);
    if (sock === undefined) {
      return errResult(`Connection to ${wsUrl} failed`);
    }
    const transport = `host:transport:${deviceSerial}`;
    const status = await adbCmdAndWait(sock, transport, false);
    if (!status.ok) return status;
    return okResult(sock);
  }

  override async createStream(svc: string): Promise<Result<WebSocketStream>> {
    const sock = await AsyncWebsocket.connect(this.wsUrl);
    if (sock === undefined) {
      return errResult(`Connection to ${this.wsUrl} failed`);
    }
    const transport = `host:transport:${this.deviceSerial}`;
    let status = await adbCmdAndWait(sock, transport, false);
    if (!status.ok) return status;
    status = await adbCmdAndWait(sock, svc, false);
    if (!status.ok) return status;
    return okResult(new WebSocketStream(sock.release()));
  }

  get connected(): boolean {
    return this.transportSock.connected;
  }

  override close(): void {
    this.transportSock.close(); // TODO disposeWebsocket()?
    // TODO close all streams.
  }
}
