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
import {WebDeviceProxyTarget as WdpDeviceProxyTarget} from './wdp_target';
import {showPopup} from '../../../../base/popup';
import {WdpDevicesResponse, WdpResponseDevice} from './wdp_interfaces';
import {AsyncGuard} from '../../../../base/async_guard';
import {disposeWebsocket} from '../../websocket/websocket_utils';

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
  private targets = new Map<string, WdpDeviceProxyTarget>();

  // Wraps the websocket listening for device changes on /track-devices.json.
  private trackDevicesConn?: TrackDevicesConnection;
  private trackDevicesGuard = new AsyncGuard<Result<TrackDevicesConnection>>();

  async *runPreflightChecks(): AsyncGenerator<PreflightCheck> {
    const trackDevConn = await this.connectIfNeeded();

    yield {
      name: 'Web Device Proxy connection',
      status: trackDevConn.ok
        ? okResult(`Connected, version: ${trackDevConn.value.wdpVersion}`)
        : trackDevConn,
    };
    if (!trackDevConn.ok) return;

    yield {
      name: 'List devices',
      status: okResult(`${this.targets.size} devices found`),
    };
  }

  async listTargets(): Promise<WdpDeviceProxyTarget[]> {
    await this.connectIfNeeded();
    return Array.from(this.targets.values());
  }

  // Returns the version of WDP (e.g. "androidbuild_web_device_proxy_linux_1.2")
  // if the connection succeeds (and populates this.targets). Otherwise returns
  // an actionable error.
  private async connectIfNeeded(): Promise<Result<TrackDevicesConnection>> {
    if (this.trackDevicesConn !== undefined) {
      return okResult(this.trackDevicesConn); // Already connected.
    }
    return this.trackDevicesGuard.run(async () => {
      const wsUrl = 'ws://127.0.0.1:9167/track-devices-json';
      let aws: AsyncWebsocket | undefined;
      for (let attempt = 0; attempt < 2; attempt++) {
        aws = await AsyncWebsocket.connect(wsUrl);
        if (aws === undefined) {
          return errResult(
            `Failed to connect to ${wsUrl}. The WDP doesn't seem to be running.` +
              `Follow the instructions on go/web-device-proxy`,
          );
        }
        const respStr = await aws.waitForString();
        const resp = JSON.parse(respStr) as WdpDevicesResponse;
        if (resp.error?.type === 'ORIGIN_NOT_ALLOWLISTED') {
          // This happens the very first time we use WDP. It just tells us we
          // need to show a popup to let the user allow our origin to talk to WDP.
          const popup = await showPopup({url: resp.error.approveUrl});
          if (popup === false) {
            return errResult('You need to enable popups and try again');
          }
          continue; // Do another attempt now that the user allowed the origin.
        }
        if (resp.error !== undefined) {
          return errResult(resp.error.message ?? 'Unknown WDP Error');
        }
        // No error, we got a valid connection with some deviceInfo.

        const ws = aws.release();
        ws.onclose = () => this.destroyTrackDevicesConnection();
        ws.onerror = () => this.destroyTrackDevicesConnection();
        ws.onmessage = (e: MessageEvent<string>) => {
          this.onTrackDevicesResponse(JSON.parse(e.data) as WdpDevicesResponse);
        };
        this.trackDevicesConn = {
          wdpVersion: resp.version ?? 'N/A',
          ws,
        };
        this.onTrackDevicesResponse(resp);
        return okResult(this.trackDevicesConn);
      } // for(attempt)
      return errResult(
        'Failed all attempts to authenticate on WDP.' +
          'You must click allow on the popup to use WDP.',
      );
    });
  }

  private destroyTrackDevicesConnection() {
    const ws = this.trackDevicesConn?.ws;
    this.trackDevicesConn = undefined;
    ws && disposeWebsocket(ws);
  }

  // This function is called every time /track-devices-json sends a new message,
  // typically every time there is a device {dis,}connection.
  private onTrackDevicesResponse(resp: WdpDevicesResponse) {
    if (resp.error !== undefined) {
      this.destroyTrackDevicesConnection();
      return;
    }

    // Build a map (serial -> device) out of the response array.
    const curDevs = new Map<string, WdpResponseDevice>(
      (resp.device ?? []).map((d) => [d.serialNumber, d]),
    );

    // Identify and disconnected devices that are no longer connected.
    for (const [serial, target] of this.targets.entries()) {
      if (!curDevs.has(serial)) {
        target.disconnect();
        this.targets.delete(serial);
      }
    }

    // Identify new devices.
    for (const [serial, devJson] of curDevs.entries()) {
      const existingDevice = this.targets.get(serial);
      if (existingDevice !== undefined) {
        // We saw the device already and have created a WdpDeviceProxyTarget.
        // The only thing we need to do is to update its descriptor, as the
        // device might transition between UNAUTHORIZED <> OFFLINE <> DEVICE.
        existingDevice.updateWdpState(devJson);
      } else {
        const wsUrl = 'ws://127.0.0.1:9167/adb-json';
        const newTarget = new WdpDeviceProxyTarget(wsUrl, devJson);
        this.targets.set(serial, newTarget);
      }
    }

    this.onTargetsChanged.notify();
  }
}

interface TrackDevicesConnection {
  wdpVersion: string;
  ws: WebSocket;
}
