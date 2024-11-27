// Copyright (C) 2024 The Android Open Source Project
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

import {assertFalse, assertTrue} from '../../base/logging';
import {App} from '../../public/app';
import {
  ProbeSetting,
  RecordConfigSection,
  RecordingConfigProbe,
} from './config/config_interfaces';
import {RecordingTarget} from './recording_target';
import {RecordingTargetProvider} from './recording_target_provider';
import {TargetPlatformId} from './target_platform';

export class RecordingManager {
  private providers = new Array<RecordingTargetProvider>();
  private platform: TargetPlatformId = 'ANDROID';
  private provider?: RecordingTargetProvider;
  private target?: RecordingTarget;
  readonly recordConfig = new RecordConfigManager();

  constructor(readonly app: App) {}

  registerProvider(provider: RecordingTargetProvider) {
    assertFalse(this.providers.includes(provider));
    this.providers.push(provider);
  }

  get currentPlatform(): TargetPlatformId {
    return this.platform;
  }

  setPlatform(platform: TargetPlatformId) {
    this.platform = platform;
    this.provider = undefined;
    // If there is only one provider for the platform, auto-select that.
    const filteredProviders = this.listProvidersForCurrentPlatform();
    if (filteredProviders.length === 1) {
      this.provider = filteredProviders[0];
    }
  }

  listProvidersForCurrentPlatform(): RecordingTargetProvider[] {
    return this.providers.filter((p) =>
      p.supportedPlatforms.includes(this.platform),
    );
  }

  get currentProvider(): RecordingTargetProvider | undefined {
    return this.provider;
  }

  async setProvider(provider: RecordingTargetProvider) {
    assertTrue(provider.supportedPlatforms.includes(this.currentPlatform));
    this.provider = provider;
    const targets = await provider.listTargets();
    if (this.target && targets.includes(this.target)) {
      return; // The currently selected target is still valid, retain it.
    }
    this.target = targets.length > 0 ? targets[0] : undefined;
  }

  // async listTargets(): Promise<RecordingTarget[]> {
  //   if (this.provider === undefined) return []
  //   return await this.provider.listTargets();
  // }

  setTarget(target: RecordingTarget) {
    this.target = target;
  }

  get currentTarget(): RecordingTarget | undefined {
    return this.target;
  }
}

export class RecordConfigManager {
  readonly sections = new Map<string, RecordConfigSection>();

  // The state of the various recording probes. The key is the ID of the probe
  // (TODO(primiano): should be disambiguated by section). The value is the
  // state as per the RecordingConfigProbe.schema.
  readonly probesEnabled = new Set<string>();

  // the key is '$probe_id/$setting_id'.
  readonly probeSetting = new Map<string, object>();

  registerSections(...sections: RecordConfigSection[]) {
    for (const section of sections) {
      assertTrue(
        !this.sections.has(section.id) ||
          this.sections.get(section.id) === section,
      );
      this.sections.set(section.id, section);
    }
  }

  static getProbeSettingKey(probe: RecordingConfigProbe, ps: ProbeSetting) {
    return `${probe.id}/${ps.id}`;
  }
}
