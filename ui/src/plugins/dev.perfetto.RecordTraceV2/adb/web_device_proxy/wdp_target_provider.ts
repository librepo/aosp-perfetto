// Copyright (C) 2025 The Android Open Source Project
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

import {errResult, okResult, Result} from '../../../../base/result';
import {PreflightCheck} from '../../interfaces/connection_check';
import {AsyncWebsocket} from '../../websocket/async_websocket';
import {RecordingTargetProvider} from '../../interfaces/recording_target_provider';
import {EvtSource} from '../../../../base/events';
import {WebDeviceProxyTarget} from './wdp_target';
import {showPopup} from '../../../../base/popup';
import {WdpDevicesResponse, WdpResponseDevice} from './wdp_interfaces';

// WDP = Web Device Proxy (go/external-web-device-proxy). This works very
// similarly to our websocket_bridge, with few differences in the handshake.
export class WebDeviceProxyTargetProvider implements RecordingTargetProvider {
  readonly id = 'adb_wdp';
  readonly name = 'ADB + WebDeviceProxy';
  readonly description =
    '(Google employees only) This option uses the adbd server and can co-exist ' +
    'with other adb-based tools. Requires go/web-device-proxy.';
  readonly icon = 'corporate_fare';
  readonly supportedPlatforms = ['ANDROID'] as const;
  readonly onTargetsChanged = new EvtSource<void>();
  private targets = new Map<string, WebDeviceProxyTarget>();
  private readonly wsUrl = 'ws://127.0.0.1:9167/adb-json';

  async *runPreflightChecks(): AsyncGenerator<PreflightCheck> {
    // TODO report the WDP version here.
    yield {
      name: 'Web Device Proxy connection',
      status: await (async (): Promise<Result<string>> => {
        const res = await this.getWdpDevices();
        if (!res.ok) return res;
        return okResult(`${res.value.length} devices found`);
      })(),
    };
  }

  async listTargets(): Promise<WebDeviceProxyTarget[]> {
    await this.refreshTargets();
    return Array.from(this.targets.values());
  }

  private async refreshTargets() {
    const adbDevices = await this.listAdbdDevices();
    // Find and disconnected devices.
    for (const [serial, target] of this.targets.entries()) {
      if (!adbDevices.has(serial)) {
        target.disconnect();
        this.targets.delete(serial);
      }
    }
    // Find new devices.
    for (const [serial, devJson] of adbDevices.entries()) {
      if (this.targets.has(serial)) continue; // We already have a target.
      const newTarget = new WebDeviceProxyTarget(this.wsUrl, devJson);
      this.targets.set(serial, newTarget);
    }
  }

  // Returns a map of device serial -> product.
  private async listAdbdDevices(): Promise<Map<string, WdpResponseDevice>> {
    const devices = new Map<string, WdpResponseDevice>();
    const res = await this.getWdpDevices();
    if (!res.ok) {
      return devices;
    }
    for (const dev of res.value) {
      devices.set(dev.serialNumber, dev);
    }
    return devices;
  }

  private async getWdpDevices(): Promise<Result<WdpResponseDevice[]>> {
    const wsUrl = 'ws://127.0.0.1:9167/track-devices-json';
    const ws = await AsyncWebsocket.connect(wsUrl);
    if (ws === undefined) {
      return errResult(
        `Failed to connect to ${wsUrl}. The WDP doesn't seem to be running.` +
          `Follow the instructions on go/web-device-proxy`,
      );
    }
    const str = await ws.waitForString();
    console.log('>>>>>>>', str); // TODO DNS
    const json = JSON.parse(str) as WdpDevicesResponse;
    if (json.error !== undefined) {
      if (json.error.type === 'ORIGIN_NOT_ALLOWLISTED') {
        const popup = await showPopup({url: json.error.approveUrl});
        if (popup === false) {
          return errResult('You need to enable popups and try again');
        }
        return await this.getWdpDevices(); // Try again
      } else {
        return errResult(json.error.message ?? 'Unknown Error');
      }
    }

    return okResult(json.device ?? []);
  }
}
