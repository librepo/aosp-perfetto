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

import {
  ANDROID_WEBUSB_TARGET_FACTORY_KIND,
  AndroidWebusbTargetFactory
} from './android_webusb_target_factory';
import {
  CHROME_WEBUSB_TARGET_FACTORY_KIND,
  ChromeTargetFactory
} from './chrome_target_factory';
import {RecordingTargetV2, TargetFactory} from './recording_interfaces_v2';

export class TargetFactoryRegistry {
  private targetFactories: Map<string, TargetFactory> = new Map();

  constructor() {
    this.targetFactories.set(
        ANDROID_WEBUSB_TARGET_FACTORY_KIND, new AndroidWebusbTargetFactory());
    this.targetFactories.set(
        CHROME_WEBUSB_TARGET_FACTORY_KIND, new ChromeTargetFactory());
  }

  listTargets(): RecordingTargetV2[] {
    const targets: RecordingTargetV2[] = [];
    for (const factory of this.targetFactories.values()) {
      targets.push(...factory.listTargets());
    }
    return targets;
  }

  listRecordingProblems(): string[] {
    const recordingProblems: string[] = [];
    for (const factory of this.targetFactories.values()) {
      recordingProblems.push(...factory.listRecordingProblems());
    }
    return recordingProblems;
  }

  connectNewTarget(targetKind: string): Promise<RecordingTargetV2> {
    return assertExists(this.targetFactories.get(targetKind))
        .connectNewTarget();
  }
}

export const targetFactoryRegistry = new TargetFactoryRegistry();
