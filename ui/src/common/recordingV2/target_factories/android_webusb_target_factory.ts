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

const SERIAL_NUMBER_ISSUE = 'an invalid serial number';
const ADB_INTERFACE_ISSUE = 'an incompatible adb interface';

function createDeviceErrorMessage(device: USBDevice, issue: string): string {
  const productName = device.productName;
  return `USB device${productName ? ' ' + productName : ''} has ${issue}`;
}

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
      return Promise.reject(
          new Error(createDeviceErrorMessage(device, SERIAL_NUMBER_ISSUE)));
    }
    if (!AdbOverUsbUtils.findInterfaceAndEndpoint(device)) {
      return Promise.reject(
          new Error(createDeviceErrorMessage(device, ADB_INTERFACE_ISSUE)));
    }

    const androidTarget = new AndroidWebusbTarget(device);
    this.targets.set(device.serialNumber, androidTarget);
    return androidTarget;
  }

  private async init(): Promise<void> {
    for (const device of await this.usb.getDevices()) {
      if (!device.serialNumber) {
        this.recordingProblems.push(
            createDeviceErrorMessage(device, SERIAL_NUMBER_ISSUE));
        continue;
      }
      if (!AdbOverUsbUtils.findInterfaceAndEndpoint(device)) {
        this.recordingProblems.push(
            createDeviceErrorMessage(device, ADB_INTERFACE_ISSUE));
        continue;
      }
      this.targets.set(device.serialNumber, new AndroidWebusbTarget(device));
    }

    this.usb.addEventListener('connect', (ev: USBConnectionEvent) => {
      if (!ev.device.serialNumber) {
        this.recordingProblems.push(
            createDeviceErrorMessage(ev.device, SERIAL_NUMBER_ISSUE));
        return;
      }
      if (!AdbOverUsbUtils.findInterfaceAndEndpoint(ev.device)) {
        this.recordingProblems.push(
            createDeviceErrorMessage(ev.device, ADB_INTERFACE_ISSUE));
        return;
      }
      this.targets.set(
          ev.device.serialNumber, new AndroidWebusbTarget(ev.device));
      window.dispatchEvent(new Event('onDeviceChange'));
    });

    this.usb.addEventListener('disconnect', async (ev: USBConnectionEvent) => {
      if (!ev.device.serialNumber) {
        this.recordingProblems.push(
            createDeviceErrorMessage(ev.device, SERIAL_NUMBER_ISSUE));
        return;
      }
      const serialNumber = ev.device.serialNumber;
      await assertExists(this.targets.get(serialNumber))
          .disconnect(
              true, `Device with serial ${serialNumber} was disconnected.`);
      this.targets.delete(serialNumber);
      window.dispatchEvent(new Event('onDeviceChange'));
    });
  }
}

if (navigator.usb) {
  targetFactoryRegistry.register(new AndroidWebusbTargetFactory(navigator.usb));
}
