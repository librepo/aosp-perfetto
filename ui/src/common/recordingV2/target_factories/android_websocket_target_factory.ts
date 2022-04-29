// Copyright (C) 2022 The Android Open Source Project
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
  ADB_WS_URL,
  buildAbdWebsocketCommand
} from '../adb_over_websocket_utils';
import {RecordingTargetV2, TargetFactory} from '../recording_interfaces_v2';
import {targetFactoryRegistry} from '../target_factory_registry';
import {AndroidWebsocketTarget} from '../targets/android_websocket_target';

export const ANDROID_WEBSOCKET_TARGET_FACTORY = 'AndroidWebsocketTargetFactory';

export class AndroidWebsocketTargetFactory implements TargetFactory {
  readonly kind = ANDROID_WEBSOCKET_TARGET_FACTORY;
  private targets: Map<string, AndroidWebsocketTarget> =
      new Map<string, AndroidWebsocketTarget>();
  private isWebsocketConnected = false;

  constructor() {
    this.init();
  }

  getName() {
    return 'Android Websocket';
  }

  listTargets(): RecordingTargetV2[] {
    return Array.from(this.targets.values());
  }

  listRecordingProblems(): string[] {
    return [];
  }

  private async init(): Promise<void> {
    const webSocket = new WebSocket(ADB_WS_URL);
    webSocket.onclose = (ev) => {
      console.log('close event: ' + JSON.stringify(ev));
      if (!this.isWebsocketConnected) {
        console.info(
            'It\'s safe to ignore the \'WebSocket connection to \'ws://127.0.0.1:8037/adb\' error above.' +
            'It occurs when checking the connection to the local Websocket server.');
      }
      this.isWebsocketConnected = false;
    };
    webSocket.onopen = () => {
      this.isWebsocketConnected = true;
      webSocket.send(buildAbdWebsocketCommand('host:track-devices'));
    };
    webSocket.onmessage = async (evt: MessageEvent) => {
      const resp = await evt.data.text();
      if (resp === '0000') {
        return;
      } else if (resp.substr(0, 4) === 'OKAY') {
        const serials = [];
        for (const line of resp.substr(8).split('\n')) {
          if (line !== '') {
            serials.push(line.split('\t')[0]);
          }
        }
        for (const serial of serials) {
          this.targets.set(serial, new AndroidWebsocketTarget(serial));
        }
        if (serials.length) {
          // TODO: maybe pass this as a callback from the UI
          window.dispatchEvent(new Event('onDeviceChange'));
        }
      } else {
        const parsedResp = resp.replace('\n', '').split('\t');
        const serial = parsedResp[0].substr(4);
        const action = parsedResp[1];
        if (action === 'offline') {
          this.targets.delete(serial);
          // TODO: maybe pass this as a callback from the UI
          window.dispatchEvent(new Event('onDeviceChange'));
        } else if (!this.targets.has(serial)) {
          this.targets.set(serial, new AndroidWebsocketTarget(serial));
          // TODO: maybe pass this as a callback from the UI
          window.dispatchEvent(new Event('onDeviceChange'));
        }
      }
    };
  }
}

targetFactoryRegistry.register(new AndroidWebsocketTargetFactory());
