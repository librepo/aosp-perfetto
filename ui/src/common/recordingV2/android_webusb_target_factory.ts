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

import {AndroidWebusbTarget} from './android_webusb_target';
import {RecordingTargetV2} from './recording_target_v2';
import {TargetFactory} from './target_factory';

export class AndroidWebusbTargetFactory implements TargetFactory {
  private targets: AndroidWebusbTarget[] = [];

  private filter = {
    classCode: 255,    // USB vendor specific code
    subclassCode: 66,  // Android vendor specific subclass
    protocolCode: 1    // Adb protocol
  };

  constructor() {
    this.init();
  }

  getName() {
    return 'Android WebUsb';
  }

  listTargets(): RecordingTargetV2[] {
    return this.targets;
  }

  async connectNewTarget(): Promise<RecordingTargetV2|undefined> {
    let device: USBDevice;
    try {
      if (!('usb' in navigator)) {
        throw new Error('WebUSB not supported by the browser (requires HTTPS)');
      }
      device = await navigator.usb.requestDevice({filters: [this.filter]});
    } catch (e) {
      const err = `No device found: ${e.name}: ${e.message}`;
      console.error(err, e);
      alert(err);
      return undefined;
    }

    if (!device.serialNumber) {
      console.error('serial number undefined');
      return undefined;
    }

    const androidTarget = new AndroidWebusbTarget(device);
    this.targets.push(androidTarget);
    return androidTarget;
  }

  private init() {
    try {
      navigator.usb.addEventListener('connect', (ev: USBConnectionEvent) => {
        const device = ev.device;
        if (!device.configuration) {
          return;
        }
        for (const intfc of device.configuration.interfaces) {
          if (intfc.alternate.interfaceClass === this.filter.classCode &&
              intfc.alternate.interfaceSubclass === this.filter.subclassCode &&
              intfc.alternate.interfaceProtocol === this.filter.protocolCode) {
            this.targets.push(new AndroidWebusbTarget(device));
            return;
          }
        }
      });

      navigator.usb.addEventListener('disconnect', (ev: USBConnectionEvent) => {
        this.targets = this.targets.filter(target => {
          return target.getSerialNumber() !== ev.device.serialNumber;
        });
      });
    } catch (e) {
      console.error('WebUSB API not supported');
    }
  }
}
