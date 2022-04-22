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

import {assertExists, assertTrue} from '../../../base/logging';
import {AdbOverUsbUtils} from '../adb_over_usb_utils';
import {RecordingTargetV2, TargetFactory} from '../recording_interfaces_v2';
import {targetFactoryRegistry} from '../target_factory_registry';
import {AndroidWebusbTarget} from '../targets/android_webusb_target';
import {ANDROID_WEBUSB_TARGET_FACTORY_KIND} from './target_factory_kinds';


export class AndroidWebusbTargetFactory implements TargetFactory {
  readonly kind = ANDROID_WEBUSB_TARGET_FACTORY_KIND;
  private targets: Map<string, AndroidWebusbTarget> =
      new Map<string, AndroidWebusbTarget>();
  private recordingProblems: string[] = [];

  constructor(private usb: USB) {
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
    const device: USBDevice = await this.usb.requestDevice(
        {filters: [AdbOverUsbUtils.ADB_DEVICE_FILTER]});
    if (!device.serialNumber) {
      return Promise.reject(new Error('device serial number undefined'));
    }

    if (!AdbOverUsbUtils.findInterfaceAndEndpoint(device)) {
      return Promise.reject(new Error(
          'newly connected device does not have an adb compatible interface'));
    }

    const androidTarget = new AndroidWebusbTarget(device);
    this.targets.set(device.serialNumber, androidTarget);
    return androidTarget;
  }

  private async init(): Promise<void> {
    for (const device of await this.usb.getDevices()) {
      if (!device.serialNumber) {
        this.createDeviceSerialNumberError(device);
        continue;
      }
      if (AdbOverUsbUtils.findInterfaceAndEndpoint(device)) {
        this.targets.set(device.serialNumber, new AndroidWebusbTarget(device));
      }
    }

    this.usb.addEventListener('connect', (ev: USBConnectionEvent) => {
      if (!ev.device.serialNumber) {
        this.createDeviceSerialNumberError(ev.device);
        return;
      }
      if (AdbOverUsbUtils.findInterfaceAndEndpoint(ev.device)) {
        this.targets.set(
            ev.device.serialNumber, new AndroidWebusbTarget(ev.device));
        window.dispatchEvent(new Event('onDeviceChange'));
      }
    });

    this.usb.addEventListener('disconnect', async (ev: USBConnectionEvent) => {
      if (!ev.device.serialNumber) {
        this.createDeviceSerialNumberError(ev.device);
        return;
      }
      const serialNumber = ev.device.serialNumber;
      const disconnectMessage =
          `Device with serial ${serialNumber} was disconnected.`;
      await assertExists(this.targets.get(serialNumber))
          .disconnect(true, disconnectMessage);
      this.targets.delete(serialNumber);
      window.dispatchEvent(new Event('onDeviceChange'));
    });
  }

  private createDeviceSerialNumberError(device: USBDevice) {
    assertTrue(device.serialNumber === undefined);
    this.recordingProblems.push(
        `USB device ${device.productName} has serial number undefined`);
  }
}

if (navigator.usb) {
  targetFactoryRegistry.register(new AndroidWebusbTargetFactory(navigator.usb));
}
