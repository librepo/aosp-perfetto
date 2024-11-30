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
import {errResult, Result} from '../../base/result';
import {App} from '../../public/app';
import {RecordSubpage} from './config/config_interfaces';
import {ConfigManager} from './config/config_manager';
import {RecordingTarget} from './recording_target';
import {RecordingTargetProvider} from './recording_target_provider';
import {RECORD_PLUGIN_SCHEMA, RecordPluginSchema} from './serialization_schema';
import {TargetPlatformId} from './target_platform';
import {TracingSession} from './tracing_session';

export class RecordingManager {
  readonly pages = new Map<string, RecordSubpage>();

  private providers = new Array<RecordingTargetProvider>();
  private platform: TargetPlatformId = 'ANDROID';
  private provider?: RecordingTargetProvider;
  private target?: RecordingTarget;
  private _tracingSession?: TracingSession;
  private _tracingSessionETA?: number;
  readonly recordConfig = new ConfigManager();

  constructor(readonly app: App) {}

  registerPage(...pages: RecordSubpage[]) {
    for (const page of pages) {
      assertTrue(!this.pages.has(page.id) || this.pages.get(page.id) === page);
      this.pages.set(page.id, page);
      if (page.kind === 'PROBES_PAGE') {
        this.recordConfig.registerProbes(page.probes);
      }
    }
  }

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

  getProvider(id: string): RecordingTargetProvider | undefined {
    return this.providers.find((p) => p.id === id);
  }

  async setProvider(provider: RecordingTargetProvider) {
    if (!provider.supportedPlatforms.includes(this.currentPlatform)) {
      // This can happen if the promise that calls refreshTargets() completes
      // after the user has switched to a different platform.
      return;
    }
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

  get tracingSession() {
    return this._tracingSession;
  }

  setTarget(target: RecordingTarget) {
    this.target = target;
  }

  get currentTarget(): RecordingTarget | undefined {
    return this.target;
  }

  get tracingSessionETA(): number | undefined {
    return this._tracingSessionETA;
  }

  async startTracing(): Promise<Result<TracingSession>> {
    if (this.target === undefined) return errResult('No target selected');

    if (this._tracingSession !== undefined) {
      this._tracingSession.cancel();
      this._tracingSession = undefined;
      this._tracingSessionETA = undefined;
    }
    const traceCfg = this.recordConfig.genTraceConfig();
    const res = await this.target.startTracing(traceCfg);
    this.app.scheduleFullRedraw('force');
    if (res.ok) {
      this._tracingSessionETA =
        performance.now() + this.recordConfig.traceConfig.durationMs;
      this._tracingSession = res.value;
    }
    return res;
  }

  serialize(): RecordPluginSchema {
    return {
      customPages: Object.fromEntries(
        Array.from(this.pages.values())
          .filter((page) => page.kind === 'CUSTOM_PAGE')
          .map((page) => [page.id, page.serialize()]),
      ),
      probes: this.recordConfig.serializeProbes(),
    };
  }

  async deserialize(jsonObj: unknown): Promise<void> {
    const res = RECORD_PLUGIN_SCHEMA.safeParse(jsonObj);
    if (!res.success) {
      console.error('Record plugin deserialization failed', res.error);
      return;
    }
    const state = res.data;
    const promises: Promise<unknown>[] = [];
    for (const [id, pageState] of Object.entries(state.customPages)) {
      const page = this.pages.get(id);
      if (page?.kind === 'CUSTOM_PAGE') {
        promises.push(Promise.resolve(page.deserialize(pageState)));
      }
    }
    await Promise.allSettled(promises);
    await this.recordConfig.deserializeProbes(state.probes);
    this.app.scheduleFullRedraw('force');
  }
}
