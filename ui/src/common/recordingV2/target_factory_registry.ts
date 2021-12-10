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

import {RecordingTarget} from '../state';

import {AndroidTargetFactory} from './android_target_factory';
import {Target} from './target';
import {TargetFactory} from './target_factory';

export type TargetVariant = 'ANDROID'|'CHROME';

export class TargetFactoryRegistry {
  protected factories: Map<TargetVariant, TargetFactory>;

  constructor() {
    this.factories = new Map<TargetVariant, TargetFactory>();
    this.factories.set('ANDROID', new AndroidTargetFactory());
  }

  matchTarget(recordingTarget: RecordingTarget): Target|undefined {
    for (const factory of this.factories.values()) {
      const target = factory.matchTarget(recordingTarget);
      if (target) {
        return target;
      }
    }
    return undefined;
  }

  getAndroidTargetFactory(): AndroidTargetFactory {
    return this.factories.get('ANDROID') as AndroidTargetFactory;
  }
}
