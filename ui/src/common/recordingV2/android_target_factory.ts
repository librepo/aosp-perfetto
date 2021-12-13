// Copyright (C) 2021 The Android Open Source Project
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

import {AdbRecordingTarget} from '../state';

import {AndroidOverWebusbTarget} from './android_over_webusb_target';
import {Target} from './target';

export class AndroidTargetFactory {
  // TODO(octaviant): make this generic when adding AndroidOverWebsocketTarget
  protected targets: Map<string, AndroidOverWebusbTarget> =
      new Map<string, AndroidOverWebusbTarget>();

  registerAndroidWebusbTarget(serial: string, usbDevice: USBDevice) {
    const existingTarget = this.targets.get(serial);
    if (!existingTarget) {
      this.targets.set(serial, new AndroidOverWebusbTarget(usbDevice));
    } else {
      existingTarget.resetUsbDevice(usbDevice);
    }
  }

  matchTarget(adbRecordingTarget: AdbRecordingTarget): Target|undefined {
    return this.targets.get(adbRecordingTarget.serial);
  }
}
