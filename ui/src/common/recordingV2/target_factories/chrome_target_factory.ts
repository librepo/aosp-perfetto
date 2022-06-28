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
  RecordingTargetV2,
  TargetFactory,
} from '../recording_interfaces_v2';
import {targetFactoryRegistry} from '../target_factory_registry';
import {ChromeTarget, EXTENSION_NOT_INSTALLED} from '../targets/chrome_target';

const CHROME_TARGET_FACTORY = 'ChromeTargetFactory';

export class ChromeTargetFactory implements TargetFactory {
  readonly kind = CHROME_TARGET_FACTORY;
  private targets: ChromeTarget[];

  constructor() {
    this.targets = [
      new ChromeTarget('Chrome', 'CHROME'),
      new ChromeTarget('ChromeOS', 'CHROME_OS'),
    ];
  }

  connectNewTarget(): Promise<RecordingTargetV2> {
    return Promise.resolve(undefined);
  }

  getName(): string {
    return 'Chrome';
  }

  listRecordingProblems(): string[] {
    const recordingProblems = [];
    if (!this.targets[0].getInfo().isExtensionInstalled) {
      // TODO: find a way of formatting the URL nicely
      recordingProblems.push(EXTENSION_NOT_INSTALLED);
    }
    return recordingProblems;
  }

  listTargets(): RecordingTargetV2[] {
    console.log('returning Chrome targets');
    return this.targets;
  }
}

// We only instantiate the factory if Perfetto UI is open in the Chrome browser.
if (window.chrome) {
  targetFactoryRegistry.register(new ChromeTargetFactory());
}
