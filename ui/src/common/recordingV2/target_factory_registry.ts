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

import {AdbRecordingTarget, isAndroidTarget, RecordingTarget} from '../state';

import {AndroidTargetFactory} from './android_target_factory';
import {Target} from './target';

export class TargetFactoryRegistry {
  private androidTargetFactory: AndroidTargetFactory;

  constructor() {
    this.androidTargetFactory = new AndroidTargetFactory();
  }

  matchTarget(recordingTarget: RecordingTarget): Target|undefined {
    if (isAndroidTarget(recordingTarget)) {
      return this.androidTargetFactory.matchTarget(
          recordingTarget as AdbRecordingTarget);
    }
    return undefined;
  }

  getAndroidTargetFactory(): AndroidTargetFactory {
    return this.androidTargetFactory;
  }
}
