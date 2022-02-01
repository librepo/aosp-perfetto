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

import {
  AndroidWebsocketTargetFactory
} from './android_websocket_target_factory';
import {AndroidWebusbTargetFactory} from './android_webusb_target_factory';
import {ChromeTargetFactory} from './chrome_target_factory';

export class TargetFactoryRegistry {
  private androidWebusbTargetFactory: AndroidWebusbTargetFactory;
  private androidWebsocketTargetFactory: AndroidWebsocketTargetFactory;
  private chromeTargetFactory: ChromeTargetFactory;

  constructor() {
    this.androidWebusbTargetFactory = new AndroidWebusbTargetFactory();
    this.androidWebsocketTargetFactory = new AndroidWebsocketTargetFactory();
    this.chromeTargetFactory = new ChromeTargetFactory();
  }

  listTargets() {
    return [
      ...this.androidWebusbTargetFactory.listTargets(),
      ...this.androidWebsocketTargetFactory.listTargets(),
      ...this.chromeTargetFactory.listTargets()
    ];
  }

  async connectNewTarget() {
    await this.androidWebusbTargetFactory.connectNewTarget();
  }
}
