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

import {assertExists} from '../../base/logging';
import {globals} from '../../frontend/globals';

import {AdbConnectionUtils} from './adb_connection_utils';
import {AndroidWebusbTarget} from './android_webusb_target';
import {RecordingTargetV2} from './recording_target_v2';
import {TargetFactory} from './target_factory';

export class AndroidWebusbTargetFactory implements TargetFactory {
  private targets: Map<string, AndroidWebusbTarget> =
      new Map<string, AndroidWebusbTarget>();

  constructor() {
    this.init();
  }

  getName() {
    return 'Android WebUsb';
  }

  listTargets(): RecordingTargetV2[] {
    return Array.from(this.targets.values());
  }

  async connectNewTarget(): Promise<RecordingTargetV2> {
    let device: USBDevice;
    try {
      if (!('usb' in navigator)) {
        return Promise.reject(
            new Error('WebUSB not supported by the browser (requires HTTPS)'));
      }
      device = await navigator.usb.requestDevice(
          {filters: [AdbConnectionUtils.ADB_DEVICE_FILTER]});
      if (!device.serialNumber) {
        return Promise.reject(new Error('device serial number undefined'));
      }
    } catch (e) {
      return Promise.reject(e);
    }

    if (!AdbConnectionUtils.findInterfaceAndEndpoint(device)) {
      return Promise.reject(new Error(
          'newly connected device does not have an adb compatible interface'));
    }

    const androidTarget = new AndroidWebusbTarget(device);
    this.targets.set(assertExists(device.serialNumber), androidTarget);
    return androidTarget;
  }

  private async init() {
    let devices: USBDevice[];

    try {
      if (!('usb' in navigator)) {
        // Here, we use console.error instead of throwing an exception because
        // we don't want the entire page to crash, in case the user doesn't
        // want to use the recording feature.
        console.error('WebUSB not supported by the browser (requires HTTPS)');
      }
      devices = await navigator.usb.getDevices();
      for (const device of devices) {
        if (AdbConnectionUtils.findInterfaceAndEndpoint(device)) {
          if (!device.serialNumber) {
            console.error('device serial number undefined');
          } else {
            this.targets.set(
                device.serialNumber, new AndroidWebusbTarget(device));
          }
        }
      }
    } catch (e) {
      console.error(`No device found: ${e.name}: ${e.message}`, e);
    }

    try {
      navigator.usb.addEventListener('connect', (ev: USBConnectionEvent) => {
        const device = ev.device;
        if (!device.configuration) {
          return;
        }

        if (AdbConnectionUtils.findInterfaceAndEndpoint(device)) {
          this.targets.set(
              assertExists(device.serialNumber),
              new AndroidWebusbTarget(device));
          globals.rafScheduler.scheduleFullRedraw();
        }
      });

      navigator.usb.addEventListener(
          'disconnect', async (ev: USBConnectionEvent) => {
            const serialNumber = assertExists(ev.device.serialNumber);
            await assertExists(this.targets.get(serialNumber)).disconnect();
            this.targets.delete(serialNumber);
            globals.rafScheduler.scheduleFullRedraw();
          });
    } catch (e) {
      const errorMessage = `WebUSB API not supported. ${e.message}`;
      alert(errorMessage);
      console.error(errorMessage);
    }
  }
}
