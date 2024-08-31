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

import {assertExists, assertTrue} from '../base/logging';
import {Registry} from '../base/registry';
import {defaultPlugins} from './default_plugins';
import {Flag, featureFlags} from './feature_flags';
import {raf} from './raf_scheduler';
import {App, AppWithoutTrace} from '../public/app';
import {
  MetricVisualisation,
  PerfettoPlugin,
  PluginDescriptor,
} from '../public/plugin';

// 'Static' registry of all known plugins.
export class PluginRegistry extends Registry<PluginDescriptor> {
  constructor() {
    super((info) => info.pluginId);
  }
}

export interface PluginDetails {
  plugin: PerfettoPlugin;
  appWithoutTrace: AppWithoutTrace;
  app?: App;
  previousOnTraceLoadTimeMillis?: number;
}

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

// These are injected by app_impl.ts to avoid having a circular dependency
// between app_impl.ts and plugin_manager.ts.
export type AppWithoutTraceFactory = (pluginId: string) => AppWithoutTrace;
export type AppFactory = (pluginId: string) => App;

export class PluginManager {
  readonly plugins = new Map<string, PluginDetails>();
  readonly registry: PluginRegistry = new PluginRegistry();
  private flags = new Map<string, Flag>();
  private appWithoutTraceFactory: AppWithoutTraceFactory;
  private appFactory ?: AppFactory;

  constructor(factory: AppWithoutTraceFactory) {
    this.appWithoutTraceFactory = factory;
  }

  // Must only be called once on startup
  async initialize(): Promise<void> {
    // Shuffle the order of plugins to weed out any implicit inter-plugin
    // dependencies.
    const pluginsShuffled = Array.from(this.registry.values())
      .map(({pluginId}) => ({pluginId, sort: Math.random()}))
      .sort((a, b) => a.sort - b.sort);

    for (const {pluginId} of pluginsShuffled) {
      const flagId = `plugin_${pluginId}`;
      const name = `Plugin: ${pluginId}`;
      const flag = featureFlags.register({
        id: flagId,
        name,
        description: `Overrides '${pluginId}' plugin.`,
        defaultValue: defaultPlugins.includes(pluginId),
      });
      this.flags.set(pluginId, flag);
      if (flag.get()) {
        await this.activatePlugin(pluginId);
      }
    }
  }

  /**
   * Enable plugin flag - i.e. configure a plugin to start on boot.
   * @param id The ID of the plugin.
   * @param now Optional: If true, also activate the plugin now.
   */
  async enablePlugin(id: string, now?: boolean): Promise<void> {
    const flag = this.flags.get(id);
    if (flag) {
      flag.set(true);
    }
    now && (await this.activatePlugin(id));
  }

  /**
   * Disable plugin flag - i.e. configure a plugin not to start on boot.
   * @param id The ID of the plugin.
   * @param now Optional: If true, also deactivate the plugin now.
   */
  async disablePlugin(id: string, now?: boolean): Promise<void> {
    const flag = this.flags.get(id);
    if (flag) {
      flag.set(false);
    }
    now && (await this.deactivatePlugin(id));
  }

  /**
   * Start a plugin just for this session. This setting is not persisted.
   * @param id The ID of the plugin to start.
   */
  async activatePlugin(id: string): Promise<void> {
    if (this.isActive(id)) {
      return;
    }

    const pluginInfo = this.registry.get(id);
    const plugin = makePlugin(pluginInfo);

    const context = this.appWithoutTraceFactory(id);

    plugin.onActivate?.(context);

    const pluginDetails: PluginDetails = {
      plugin,
      appWithoutTrace: context,
    };
    assertTrue(id === pluginDetails.appWithoutTrace.pluginId);

    // If a trace is already loaded when plugin is activated, make sure to
    // call onTraceLoad().
    if (this.appFactory) {
      await doPluginTraceLoad(pluginDetails, this.appFactory);
      await doPluginTraceReady(pluginDetails);
    }

    this.plugins.set(id, pluginDetails);

    raf.scheduleFullRedraw();
  }

  /**
   * Stop a plugin just for this session. This setting is not persisted.
   * @param id The ID of the plugin to stop.
   */
  async deactivatePlugin(id: string): Promise<void> {
    const pluginDetails = this.getPluginContext(id);
    if (pluginDetails === undefined) {
      return;
    }
    const {appWithoutTrace: context, plugin} = pluginDetails;

    await doPluginTraceUnload(pluginDetails);

    plugin.onDeactivate && plugin.onDeactivate(context);
    context[Symbol.dispose]();

    this.plugins.delete(id);

    raf.scheduleFullRedraw();
  }

  /**
   * Restore all plugins enable/disabled flags to their default values.
   * @param now Optional: Also activates/deactivates plugins to match flag
   * settings.
   */
  async restoreDefaults(now?: boolean): Promise<void> {
    for (const plugin of this.registry.values()) {
      const pluginId = plugin.pluginId;
      const flag = assertExists(this.flags.get(pluginId));
      flag.reset();
      if (now) {
        if (flag.get()) {
          await this.activatePlugin(plugin.pluginId);
        } else {
          await this.deactivatePlugin(plugin.pluginId);
        }
      }
    }
  }

  isActive(pluginId: string): boolean {
    return this.getPluginContext(pluginId) !== undefined;
  }

  isEnabled(pluginId: string): boolean {
    return Boolean(this.flags.get(pluginId)?.get());
  }

  getPluginContext(pluginId: string): PluginDetails | undefined {
    return this.plugins.get(pluginId);
  }

  async onTraceLoad(
    appFactory: AppFactory,
    beforeEach?: (id: string) => void,
  ): Promise<void> {
    this.appFactory = appFactory;

    // Shuffle the order of plugins to weed out any implicit inter-plugin
    // dependencies.
    const pluginsShuffled = Array.from(this.plugins.entries())
      .map(([id, plugin]) => ({id, plugin, sort: Math.random()}))
      .sort((a, b) => a.sort - b.sort);

    // Awaiting all plugins in parallel will skew timing data as later plugins
    // will spend most of their time waiting for earlier plugins to load.
    // Running in parallel will have very little performance benefit assuming
    // most plugins use the same engine, which can only process one query at a
    // time.
    for (const {id, plugin} of pluginsShuffled) {
      beforeEach?.(id);
      await doPluginTraceLoad(plugin, appFactory);
    }
  }

  async onTraceReady(): Promise<void> {
    const pluginsShuffled = Array.from(this.plugins.values())
      .map((plugin) => ({plugin, sort: Math.random()}))
      .sort((a, b) => a.sort - b.sort);

    for (const {plugin} of pluginsShuffled) {
      await doPluginTraceReady(plugin);
    }
  }

  onTraceClose() {
    for (const pluginDetails of this.plugins.values()) {
      doPluginTraceUnload(pluginDetails);
    }
    this.appFactory = undefined;
  }

  metricVisualisations(): MetricVisualisation[] {
    return Array.from(this.plugins.values()).flatMap((ctx) => {
      const tracePlugin = ctx.plugin;
      if (tracePlugin.metricVisualisations) {
        return tracePlugin.metricVisualisations(ctx.appWithoutTrace);
      } else {
        return [];
      }
    });
  }
}

async function doPluginTraceReady(pluginDetails: PluginDetails): Promise<void> {
  const {plugin, app: traceContext} = pluginDetails;
  await Promise.resolve(plugin.onTraceReady?.(assertExists(traceContext)));
  raf.scheduleFullRedraw();
}

async function doPluginTraceLoad(
  pluginDetails: PluginDetails,
  appFactory: AppFactory,
): Promise<void> {
  const {plugin} = pluginDetails;

  const traceCtx = appFactory(pluginDetails.appWithoutTrace.pluginId);
  pluginDetails.app = traceCtx;

  const startTime = performance.now();
  await Promise.resolve(plugin.onTraceLoad?.(traceCtx));
  const loadTime = performance.now() - startTime;
  pluginDetails.previousOnTraceLoadTimeMillis = loadTime;

  raf.scheduleFullRedraw();
}

async function doPluginTraceUnload(
  pluginDetails: PluginDetails,
): Promise<void> {
  const {app: traceContext, plugin} = pluginDetails;

  if (traceContext) {
    plugin.onTraceUnload && (await plugin.onTraceUnload(traceContext));
    traceContext[Symbol.dispose]();
    pluginDetails.app = undefined;
  }
}
