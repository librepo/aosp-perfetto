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

import {assertExists} from '../../../base/logging';
import {
  buildAbdWebsocketCommand,
  DEFAULT_ADB_WS_URL
} from '../adb_over_websocket_utils';
import {
  OnTargetChangedCallback,
  RecordingTargetV2,
  TargetFactory
} from '../recording_interfaces_v2';
import {targetFactoryRegistry} from '../target_factory_registry';
import {AndroidWebsocketTarget} from '../targets/android_websocket_target';

export const ANDROID_WEBSOCKET_TARGET_FACTORY = 'AndroidWebsocketTargetFactory';

export class AndroidWebsocketTargetFactory implements TargetFactory {
  readonly kind = ANDROID_WEBSOCKET_TARGET_FACTORY;
  onDevicesChanged?: OnTargetChangedCallback;
  private targets: Map<string, AndroidWebsocketTarget> =
      new Map<string, AndroidWebsocketTarget>();
  private websocketUrl?: string;
  private websocket?: WebSocket;

  constructor() {
    this.initWebsocket(DEFAULT_ADB_WS_URL);
  }

  getName() {
    return 'Android Websocket';
  }

  listTargets(): RecordingTargetV2[] {
    console.log(
        'listing websocket targets: ' + JSON.stringify(this.targets.values()));
    return Array.from(this.targets.values());
  }

  listRecordingProblems(): string[] {
    return [];
  }

  connectNewTarget(): Promise<RecordingTargetV2> {
    return Promise.reject();
  }

  async initWebsocket(desiredWebsocketUrl: string): Promise<void> {
    console.log('WSSSS in AndroidWebsocketTargetFactory.initWebsocket');
    // let hasEstablishedInitialConnection = false;
    if (this.websocket && desiredWebsocketUrl === this.websocketUrl) {
      return;
    }

    if (desiredWebsocketUrl !== this.websocketUrl) {
      this.websocketUrl = desiredWebsocketUrl;
    }

    this.websocket = new WebSocket(this.websocketUrl);

    this.websocket.onclose = () => {
      console.info(
          `It's safe to ignore the 'WebSocket connection to ${
              DEFAULT_ADB_WS_URL}' error above.` +
          'It occurs when checking the connection to the local Websocket server.');
      this.websocket = undefined;
      // if (hasEstablishedInitialConnection) {
      //   throw Error('Unexpected Websocket disconnect.');
      // }
    };

    this.websocket.onopen = () => {
      console.log('registering AndroidWebsocketTargetFactory');
      // hasEstablishedInitialConnection = true;
      assertExists(this.websocket)
          .send(buildAbdWebsocketCommand('host:track-devices'));
    };

    this.websocket.onmessage = async (evt: MessageEvent) => {
      const resp = await evt.data.text();
      console.log(
          'in the websocket, received response: ' + JSON.stringify(resp));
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
        if (serials.length && this.onDevicesChanged) {
          this.onDevicesChanged();
        }
      } else {
        const parsedResp = resp.replace('\n', '').split('\t');
        const serial = parsedResp[0].substr(4);
        const action = parsedResp[1];
        if (action === 'offline') {
          this.targets.delete(serial);
          // TODO: maybe pass this as a callback from the UI
          if (this.onDevicesChanged) {
            this.onDevicesChanged();
          }
        } else if (!this.targets.has(serial)) {
          this.targets.set(serial, new AndroidWebsocketTarget(serial));
          // TODO: maybe pass this as a callback from the UI
          if (this.onDevicesChanged) {
            console.log('changing WSS with new serial: ' + serial);
            this.onDevicesChanged();
          }
        }
      }
    };
  }
}

targetFactoryRegistry.register(new AndroidWebsocketTargetFactory());