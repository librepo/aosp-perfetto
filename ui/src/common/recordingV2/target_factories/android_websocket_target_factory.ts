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
import {RECORDING_V2_FLAG} from '../../feature_flags';
import {buildAbdWebsocketCommand} from '../adb_over_websocket_utils';
import {
  OnTargetChangedCallback,
  RecordingTargetV2,
  TargetFactory,
} from '../recording_interfaces_v2';
import {targetFactoryRegistry} from '../target_factory_registry';
import {AndroidWebsocketTarget} from '../targets/android_websocket_target';

export const ANDROID_WEBSOCKET_TARGET_FACTORY = 'AndroidWebsocketTargetFactory';

// information received over the websocket regarding a device
// Ex: "${serialNumber} authorized"
interface TrackDevices {
  serialNumber: string;
  action: string;
}

class WebsocketConnection {
  private targets: Map<string, AndroidWebsocketTarget> =
      new Map<string, AndroidWebsocketTarget>();

  constructor(
      private websocket: WebSocket, public websocketUrl: string,
      private factory: AndroidWebsocketTargetFactory) {
    this.initWebsocket();
  }

  listTargets(): RecordingTargetV2[] {
    return Array.from(this.targets.values());
  }

  // Setup websocket callbacks.
  initWebsocket(): void {
    // once the websocket is open, we start tracking the devices
    this.websocket.onopen = () => {
      assertExists(this.websocket)
          .send(buildAbdWebsocketCommand('host:track-devices'));
    };

    this.websocket.onmessage = async (evt: MessageEvent) => {
      const resp = await evt.data.text();
      console.log('on the websocket, received: ' + JSON.stringify(resp));
      if (resp === '0000') {
        return;
      } else if (resp.substr(0, 4) === 'OKAY') {
        // When we first connect we receive a message of type:
        // "OKAY${message.length}SN1\tauthorized\n
        // {message.length}SN2\tunauthorized\n..."
        // where SN is the device serial number
        // For instance:
        // "OKAY001c02121FQC200180\tunauthorized\n"
        this.trackDevices(resp.substr(4));
      } else {
        // The socket stays open and we can receive the following messages:
        // "{message.length}SN\tauthorized"
        // "{message.length}SN\tunauthorized"
        // "{message.length}SN\tonline"
        // "{message.length}SN\toffline"
        this.trackDevices(resp);
      }
    };
  }

  // Handle messages received over the websocket regarding devices connecting
  // or disconnecting.
  trackDevices(message: string) {
    const trackDevices: TrackDevices[] = [];
    for (const line of message.split('\n')) {
      if (line !== '') {
        const words = line.substr(4).split('\t');
        trackDevices.push({serialNumber: words[0], action: words[1]});
      }
    }

    // When a SN becomes offline, we should remove it from the list
    // of targets. Otherwise, we should check if it maps to a target. If the
    // SN does not map to a target, we should create one for it.
    let targetsUpdated = false;
    for (const trackDevice of trackDevices) {
      if (trackDevice.action === 'offline') {
        const target = this.targets.get(trackDevice.serialNumber);
        if (target === undefined) {
          continue;
        }
        target.disconnect();
        this.targets.delete(trackDevice.serialNumber);
        targetsUpdated = true;
      } else if (!this.targets.has(trackDevice.serialNumber)) {
        this.targets.set(
            trackDevice.serialNumber,
            new AndroidWebsocketTarget(
                trackDevice.serialNumber, this.websocketUrl));
        targetsUpdated = true;
      }
    }

    // Notify the calling code that the list of targets has been updated.
    if (targetsUpdated && this.factory.onDevicesChanged) {
      this.factory.onDevicesChanged();
    }
  }

  close() {
    // we close all the existing targets because we allow connecting to only
    // one websocket server endpoint
    for (const target of this.targets.values()) {
      target.disconnect();
    }
    this.targets.clear();
    this.websocket.close();
  }
}

export class AndroidWebsocketTargetFactory implements TargetFactory {
  readonly kind = ANDROID_WEBSOCKET_TARGET_FACTORY;
  onDevicesChanged?: OnTargetChangedCallback;
  private websocketConnection?: WebsocketConnection;

  constructor() {}

  getName() {
    return 'Android Websocket';
  }

  listTargets(): RecordingTargetV2[] {
    return this.websocketConnection ? this.websocketConnection.listTargets() :
                                      [];
  }

  // At present we don't have a usecase for this interface method. During
  // websocket setup, our only current source for errors is websocket.onerror,
  // which does not return an error message.
  listRecordingProblems(): string[] {
    return [];
  }

  // This interface method can not return anything because a websocket target
  // can not be created on user input. It can only be created when the websocket
  // server detects a new target.
  connectNewTarget(): Promise<RecordingTargetV2> {
    return Promise.reject(new Error(
        'The websocket can only automatically connect targets ' +
        'when they become available.'));
  }

  tryEstablishWebsocket(websocketUrl: string) {
    if (this.websocketConnection) {
      if (this.websocketConnection.websocketUrl === websocketUrl) {
        return;
      } else {
        this.websocketConnection.close();
      }
    }

    try {
      const websocket = new WebSocket(websocketUrl);
      this.websocketConnection =
          new WebsocketConnection(websocket, websocketUrl, this);
    } catch {
      console.info(
          `It's safe to ignore the 'WebSocket connection to ${
              websocketUrl}' error above. It occurs when checking the ` +
          'connection to the local Websocket server.');
    }
  }
}

// We only want to instantiate this class if Recording V2 is enabled.
if (RECORDING_V2_FLAG.get()) {
  targetFactoryRegistry.register(new AndroidWebsocketTargetFactory());
}
