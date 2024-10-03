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

import {assertExists, assertTrue} from '../base/logging';
import {App} from '../public/app';
import {TraceImpl} from './trace_impl';
import {CommandManagerImpl} from './command_manager';
import {OmniboxManagerImpl} from './omnibox_manager';
import {raf} from './raf_scheduler';
import {SidebarManagerImpl} from './sidebar_manager';
import {TraceSource} from '../public/trace_source';
import {PostedTrace} from '../common/actions';
import {SerializedAppState} from '../common/state_serialization_schema';
import {PluginManager} from './plugin_manager';

// The pseudo plugin id used for the core instance of AppImpl.

export const CORE_PLUGIN_ID = '__core__';

type LoadTraceFunction = (src: TraceSource) => Promise<TraceImpl>;

/**
 * Handles the global state of the ui, for anything that is not related to a
 * specific trace. This is always available even before a trace is loaded (in
 * contrast to TraceContext, which is bound to the lifetime of a trace).
 * There is only one instance in total of this class (see instance()).
 * This class is only exposed to TraceImpl, nobody else should refer to this
 * and should use AppImpl instead.
 */
export class AppContext {
  readonly commandMgr = new CommandManagerImpl();
  readonly omniboxMgr = new OmniboxManagerImpl();
  readonly sidebarMgr = new SidebarManagerImpl();
  readonly pluginMgr: PluginManager;

  // TODO(primiano): this injection is needed to avoid circular dependencies
  // between globals and this file. It can be removed once trace_loader.ts
  // doesn't make use of globals anymore.
  loadTraceFunction?: LoadTraceFunction = undefined;

  constructor() {
    this.pluginMgr = new PluginManager({
      forkForPlugin: (p) => AppImpl.instance.forkForPlugin(p),
      get trace() {
        return AppImpl.instance.trace;
      },
    });
  }

  // This is set to true when calling loadTrace() and cleared when it resolves.
  isLoadingTrace = false;
}

/*
 * Every plugin gets its own instance. This is how we keep track
 * what each plugin is doing and how we can blame issues on particular
 * plugins.
 * The instance exists for the whole duration a plugin is active.
 */

export class AppImpl implements App {
  private appCtx: AppContext;
  readonly pluginId: string;
  private currentTrace?: TraceImpl;

  private constructor(appCtx: AppContext, pluginId: string) {
    this.appCtx = appCtx;
    this.pluginId = pluginId;
  }

  // Gets access to the one instance that the core can use. Note that this is
  // NOT the only instance, as other AppImpl instance will be created for each
  // plugin.
  private static _instance: AppImpl;

  static initialize() {
    assertTrue(AppImpl._instance === undefined);
    AppImpl._instance = new AppImpl(new AppContext(), CORE_PLUGIN_ID);
  }

  static get instance(): AppImpl {
    return assertExists(AppImpl._instance);
  }

  get commands(): CommandManagerImpl {
    return this.appCtx.commandMgr;
  }

  get sidebar(): SidebarManagerImpl {
    return this.appCtx.sidebarMgr;
  }

  get omnibox(): OmniboxManagerImpl {
    return this.appCtx.omniboxMgr;
  }

  get plugins(): PluginManager {
    return this.appCtx.pluginMgr;
  }

  get trace(): TraceImpl | undefined {
    return this.currentTrace;
  }

  scheduleRedraw(): void {
    raf.scheduleFullRedraw();
  }

  forkForPlugin(pluginId: string): AppImpl {
    assertTrue(pluginId != CORE_PLUGIN_ID);
    return new AppImpl(this.appCtx, pluginId);
  }

  openTraceFromFile(file: File): void {
    this.loadTrace({type: 'FILE', file});
  }

  openTraceFromUrl(url: string, serializedAppState?: SerializedAppState) {
    this.loadTrace({type: 'URL', url, serializedAppState});
  }

  openTraceFromBuffer(postMessageArgs: PostedTrace): void {
    this.loadTrace({type: 'ARRAY_BUFFER', ...postMessageArgs});
  }

  openTraceFromHttpRpc(): void {
    this.loadTrace({type: 'HTTP_RPC'});
  }

  setLoadTraceFunction(f: LoadTraceFunction) {
    this.appCtx.loadTraceFunction = f;
  }

  private async loadTrace(src: TraceSource) {
    // TODO clearTraceState DNS
    assertTrue(this.pluginId === CORE_PLUGIN_ID);
    this.appCtx.isLoadingTrace = true;
    this.closeCurrentTrace();
    try {
      const loadTrace = assertExists(this.appCtx.loadTraceFunction);
      this.currentTrace = await loadTrace(src);
    } finally {
      this.appCtx.isLoadingTrace = false;
    }
    raf.scheduleFullRedraw();
  }

  closeCurrentTrace() {
    // This method should be called only on the core instance, plugins don't
    // have access to openTrace*() methods.
    assertTrue(this.pluginId === CORE_PLUGIN_ID);
    this.omnibox.reset();

    if (this.currentTrace === undefined) return;

    this.appCtx.pluginMgr.onTraceClose();
    // This will trigger the unregistration of trace-scoped commands and
    // sidebar menuitems (and few similar things).
    this.currentTrace[Symbol.dispose]();
    // globals.engines.delete(this.engineId);
    this.currentTrace = undefined;
  }

  get isLoadingTrace() {
    return this.appCtx.isLoadingTrace;
  }

  // Nobody other than TraceImpl's constructor should ever refer to this (hence
  // the mysterious underscore). This is necessary to avoid circular
  // dependencies between trace_impl.ts and app_impl.ts.
  get __appCtx() {
    return this.appCtx;
  }
}
