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
import {TargetFactory} from './target_factory';

export class AndroidTargetFactory extends TargetFactory {
  registerAndroidWebusbTarget(
      adbRecordingTarget: AdbRecordingTarget, usbDevice: USBDevice) {
    const existingSerials: Set<string> = new Set<string>();
    for (const target of this.targets.keys()) {
      existingSerials.add((target as AdbRecordingTarget).serial);
    }

    if (!(existingSerials.has(adbRecordingTarget.serial))) {
      this.targets.set(
          adbRecordingTarget, new AndroidOverWebusbTarget(usbDevice));
      console.log('NEW DEVICE serial: ' + adbRecordingTarget.serial);
    }
    console.log('OLD DEVICE serial: ' + adbRecordingTarget.serial);
  }
}