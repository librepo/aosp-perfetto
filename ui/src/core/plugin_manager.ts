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

import {Registry} from '../base/registry';
import {App} from '../public/app';
import {
  MetricVisualisation,
  PerfettoPlugin,
  PluginDescriptor,
} from '../public/plugin';
import {Trace} from '../public/trace';
import {defaultPlugins} from './default_plugins';
import {featureFlags, Flag} from './feature_flags';
import {raf} from './raf_scheduler';
import {TraceImpl} from './trace_impl';

// The pseudo plugin id used for the core instance of AppImpl.
export const CORE_PLUGIN_ID = '__core__';

function makePlugin(info: PluginDescriptor): PerfettoPlugin {
  const {plugin} = info;

  // Class refs are functions, concrete plugins are not
  if (typeof plugin === 'function') {
    const PluginClass = plugin;
    return new PluginClass();
  } else {
    return plugin;
  }
}

// This interface injects AppImpl's methods into PluginManager to avoid
// circular dependencies between PluginManager and AppImpl.
export interface PluginAppInterface {
  forkForPlugin(pluginId: string): App;
  get trace(): TraceImpl | undefined;
}

export interface PluginContainer {
  readonly desc: PluginDescriptor;
  readonly flag: Flag;
  readonly plugin: PerfettoPlugin;
  active: boolean;
  lastLoadTimeMs?: number;
  app?: App;
  trace?: Trace;
}

/**
 * Holds references to all plugins
 */
export class PluginManager {
  private _needsRestart = false;
  private readonly registry = new Registry<PluginContainer>(
    (x) => x.desc.pluginId,
  );
  private orderedPlugins: ReadonlyArray<PluginContainer> = [];

  get needsRestart() {
    return this._needsRestart;
  }

  constructor(private readonly app: PluginAppInterface) {}

  registerPlugin(desc: PluginDescriptor) {
    const flagId = `plugin_${desc.pluginId}`;
    const name = `Plugin: ${desc.pluginId}`;
    const flag = featureFlags.register({
      id: flagId,
      name,
      description: `Overrides '${desc.pluginId}' plugin.`,
      defaultValue: defaultPlugins.includes(desc.pluginId),
    });
    this.registry.register({
      desc,
      flag,
      active: false,
      plugin: makePlugin(desc),
    });
  }

  get plugins() {
    return this.registry.valuesAsArray();
  }

  enablePlugin(id: string) {
    this.registry.get(id).flag.set(true);
    this._needsRestart = true;
    raf.scheduleFullRedraw();
  }

  disablePlugin(id: string) {
    this.registry.get(id).flag.set(false);
    this._needsRestart = true;
    raf.scheduleFullRedraw();
  }

  resetPlugin(id: string) {
    this.registry.get(id).flag.reset();
    this._needsRestart = true;
    raf.scheduleFullRedraw();
  }

  // Must only be called once on startup TODO(stevegolton): Let's try to find a
  // way to do this in the constructor. Initializes all flags, constructs all
  // plugins, creates app contexts for all plugins and activates all plugins.
  initialize(overrides: ReadonlyArray<string> = []) {
    // Check if any plugins in defaultPlugins are not registered
    const badDefaults = defaultPlugins.filter((id) => !this.registry.has(id));
    if (badDefaults.length > 0) {
      throw new Error(`Missing defaults: ${badDefaults}`);
    }
    // Create a list of all plugins in dependency order
    const orderedPlugins: Array<PluginContainer> = [];
    const addPlugin = (p: PluginContainer, stack: string[] = []) => {
      if (orderedPlugins.includes(p)) {
        return;
      }
      if (stack.includes(p.desc.pluginId)) {
        throw new Error(
          `Cyclic plugin dependency detected: ${stack.concat(p.desc.pluginId).join(' -> ')}`,
        );
      }
      stack.push(p.desc.pluginId);
      // Add all deps first
      p.desc.dependencies?.forEach((d) => {
        addPlugin(this.registry.get(d), stack);
      });
      orderedPlugins.push(p);
      stack.pop();
    };
    this.orderedPlugins = orderedPlugins;
    this.registry
      .valuesAsArray()
      .filter((p) => p.flag.get() || overrides.includes(p.desc.pluginId))
      .forEach((p) => addPlugin(p));
    this.orderedPlugins.forEach((p) => {
      const app = this.app.forkForPlugin(p.desc.pluginId);
      p.plugin.onActivate?.(app);
      p.active = true;
      p.app = app;
    });
  }

  async onTraceLoad(
    traceCore: TraceImpl,
    beforeEach?: (id: string) => void,
  ): Promise<void> {
    // Awaiting all plugins in parallel will skew timing data as later plugins
    // will spend most of their time waiting for earlier plugins to load.
    // Running in parallel will have very little performance benefit assuming
    // most plugins use the same engine, which can only process one query at a
    // time.
    for (const p of this.orderedPlugins) {
      beforeEach?.(p.desc.pluginId);
      const trace = traceCore.forkForPlugin(p.desc.pluginId);
      p.trace = trace;

      const before = performance.now();
      await p.plugin.onTraceLoad?.(trace);
      p.lastLoadTimeMs = performance.now() - before;
    }
  }

  async onTraceReady(): Promise<void> {
    for (const p of this.orderedPlugins) {
      if (p.trace) {
        await p.plugin.onTraceReady?.(p.trace);
      }
    }
  }

  async onTraceClose() {
    console.log('unloading trace');
  }

  metricVisualisations(): MetricVisualisation[] {
    return Array.from(this.orderedPlugins.values()).flatMap((ctx) => {
      const tracePlugin = ctx.plugin;
      if (tracePlugin.metricVisualisations && ctx.app) {
        return tracePlugin.metricVisualisations(ctx.app);
      } else {
        return [];
      }
    });
  }
}
