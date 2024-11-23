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
import {exists} from '../../../../base/utils';
import {PreflightCheck} from '../../connection_check';
import {AsyncWebsocket} from './async_websocket';
import {RecordingTargetProvider} from '../../recording_target_provider';
import {AdbWebsocketTarget} from './adb_websocket_target';
import {adbCmdAndWait} from './adb_websocket_utils';

export class AdbWebsocketTargetProvider implements RecordingTargetProvider {
  readonly name = 'ADBd + WebSocket';
  readonly description =
    'This option uses the adbd server and can co-exist with other adb-based tools. Requires launching the websocket_bridge on the host.';
  readonly icon = 'lan';
  readonly supportedPlatforms = ['ANDROID'] as const;

  private readonly wsHost = '127.0.0.1:8037';

  *runPreflightChecks(): IterableIterator<PreflightCheck> {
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
