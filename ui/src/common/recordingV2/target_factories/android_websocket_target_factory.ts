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
import {buildAbdWebsocketCommand} from '../adb_over_websocket_utils';
import {
  OnTargetChangedCallback,
  RecordingTargetV2,
  TargetFactory
} from '../recording_interfaces_v2';
import {targetFactoryRegistry} from '../target_factory_registry';
import {AndroidWebsocketTarget} from '../targets/android_websocket_target';

const DEFAULT_ADB_WS_URL = 'ws://127.0.0.1:8037/adb';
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
    return Array.from(this.targets.values());
  }

  // At present we don't have a usecase for this interface method. During
  // initialisation, our only current source for errors is websocket.onerror,
  // which does not return an error message.
  listRecordingProblems(): string[] {
    return [];
  }

  // This interface method can not return anything because a websocket target
  // can not be created on user input. It can only be created when the websocket
  // server detects a new target.
  connectNewTarget(): Promise<RecordingTargetV2> {
    return Promise.reject(
        'The websocket can only automatically connect targets ' +
        'when they become available.');
  }

  // The caller can specify a custom websocket URL.
  async initWebsocket(desiredWebsocketUrl: string): Promise<void> {
    if (this.websocket && desiredWebsocketUrl === this.websocketUrl) {
      // we already connected a websocket to the correct endpoint, no need to
      // do anything else
      return;
    }
    if (desiredWebsocketUrl !== this.websocketUrl) {
      this.websocketUrl = desiredWebsocketUrl;
      if (this.websocket) {
        this.websocket.close();
      }
      // we close all the existing targets because we allow connecting to only
      // one websocket server endpoint
      for (const target of this.targets.values()) {
        target.disconnect();
      }
    }

    this.websocket = new WebSocket(this.websocketUrl);

    this.websocket.onclose = () => {
      console.info(
          `It's safe to ignore the 'WebSocket connection to ${
              desiredWebsocketUrl}' error above. It occurs when checking the ` +
          'connection to the local Websocket server.');
      this.websocket = undefined;
    };

    // once the websocket is open, we start tracking the devices
    this.websocket.onopen = () => {
      assertExists(this.websocket)
          .send(buildAbdWebsocketCommand('host:track-devices'));
    };

    this.websocket.onmessage = async (evt: MessageEvent) => {
      const resp = await evt.data.text();
      if (resp === '0000') {
        return;
      } else if (resp.substr(0, 4) === 'OKAY') {
        // When we first connect we receive a message of type:
        // "OKAY${message.length}DSN1\tauthorized\nDSN2\tunauthorized\n..."
        // where DSN is device serial number
        // For instance:
        // "OKAY001c02121FQC200180\tunauthorized\n"

        // We extract the DSNs and create new targets for them
        const serials = [];
        for (const line of resp.substr(8).split('\n')) {
          if (line !== '') {
            serials.push(line.split('\t')[0]);
          }
        }
        for (const serial of serials) {
          this.targets.set(
              serial,
              new AndroidWebsocketTarget(
                  serial, assertExists(this.websocketUrl)));
        }
        if (serials.length && this.onDevicesChanged) {
          this.onDevicesChanged();
        }
      } else {
        // The socket stays open and we can receive the following messages:
        // "{message.length}DSN\tauthorized"
        // "{message.length}DSN\tunauthorized"
        // "{message.length}DSN\tonline"
        // "{message.length}DSN\toffline"
        // When a DSN becomes offline, we should remove it from the list
        // of targets. Otherwise, we should check if it maps to a target. If the
        // DSN does not map to a target, we should create one for it.
        const parsedResp = resp.replace('\n', '').split('\t');
        const serial = parsedResp[0].substr(4);
        const action = parsedResp[1];
        if (action === 'offline') {
          if (!this.targets.has(serial)) {
            return;
          }
          const target = assertExists(this.targets.get(serial));
          target.disconnect();
          this.targets.delete(serial);
          if (this.onDevicesChanged) {
            this.onDevicesChanged();
          }
        } else if (!this.targets.has(serial)) {
          this.targets.set(
              serial,
              new AndroidWebsocketTarget(
                  serial, assertExists(this.websocketUrl)));
          if (this.onDevicesChanged) {
            this.onDevicesChanged();
          }
        }
      }
    };
  }
}

targetFactoryRegistry.register(new AndroidWebsocketTargetFactory());
