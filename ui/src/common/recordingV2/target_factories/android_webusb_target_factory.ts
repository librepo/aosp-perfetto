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
import {AdbOverUsbUtils} from '../adb_over_usb_utils';
import {RecordingTargetV2, TargetFactory} from '../recording_interfaces_v2';
import {targetFactoryRegistry} from '../target_factory_registry';
import {AndroidWebusbTarget} from '../targets/android_webusb_target';

export const ANDROID_WEBUSB_TARGET_FACTORY_KIND = 'AndroidWebusbTargetFactory';

export class AndroidWebusbTargetFactory implements TargetFactory {
  readonly kind = ANDROID_WEBUSB_TARGET_FACTORY_KIND;
  private targets: Map<string, AndroidWebusbTarget> =
      new Map<string, AndroidWebusbTarget>();
  private recordingProblems: string[] = [];

  constructor() {
    this.init();
  }

  getName() {
    return 'Android WebUsb';
  }

  listTargets(): RecordingTargetV2[] {
    return Array.from(this.targets.values());
  }

  listRecordingProblems(): string[] {
    return this.recordingProblems;
  }

  async connectNewTarget(): Promise<RecordingTargetV2> {
    let device: USBDevice;
    if (!navigator.usb) {
      return Promise.reject(
          new Error('WebUSB not supported by the browser (requires HTTPS)'));
    }
    device = await navigator.usb.requestDevice(
        {filters: [AdbOverUsbUtils.ADB_DEVICE_FILTER]});
    if (!device.serialNumber) {
      return Promise.reject(new Error('device serial number undefined'));
    }

    if (!AdbOverUsbUtils.findInterfaceAndEndpoint(device)) {
      return Promise.reject(new Error(
          'newly connected device does not have an adb compatible interface'));
    }

    const androidTarget = new AndroidWebusbTarget(device);
    this.targets.set(assertExists(device.serialNumber), androidTarget);
    return androidTarget;
  }

  private async init(): Promise<void> {
    let devices: USBDevice[];

    if (!navigator.usb) {
      // Here, we don't throw an exception because
      // we don't want the entire page to crash, in case the user doesn't
      // want to use the recording feature.
      this.recordingProblems.push(
          'WebUSB not supported by the browser (requires HTTPS)');
      return;
    }
    devices = await navigator.usb.getDevices();
    for (const device of devices) {
      if (AdbOverUsbUtils.findInterfaceAndEndpoint(device)) {
        if (device.serialNumber) {
          this.targets.set(
              device.serialNumber, new AndroidWebusbTarget(device));
        } else {
          this.recordingProblems.push('device serial number undefined');
        }
      }
    }

    navigator.usb.addEventListener('connect', (ev: USBConnectionEvent) => {
      const device = ev.device;
      if (!device.configuration) {
        return;
      }

      if (AdbOverUsbUtils.findInterfaceAndEndpoint(device)) {
        this.targets.set(
            assertExists(device.serialNumber), new AndroidWebusbTarget(device));
        window.dispatchEvent(new Event('onDeviceChange'));
      }
    });

    navigator.usb.addEventListener(
        'disconnect', async (ev: USBConnectionEvent) => {
          const serialNumber = assertExists(ev.device.serialNumber);
          const disconnectMessage =
              `Device with serial ${serialNumber} was disconnected.`;
          await assertExists(this.targets.get(serialNumber))
              .disconnect(true, disconnectMessage);
          this.targets.delete(serialNumber);
          window.dispatchEvent(new Event('onDeviceChange'));
        });
  }
}

targetFactoryRegistry.register(new AndroidWebusbTargetFactory());
