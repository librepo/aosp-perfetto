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

import {PromptOption, TraceInfo} from 'src/public/app';
import {DisposableStack} from '../base/disposable_stack';
import {TimeSpan} from '../base/time';
import {globals} from '../frontend/globals';
import {addQueryResultsTab} from '../frontend/query_result_tab';
import {App, AppWithoutTrace, SidebarMenuItem} from '../public/app';
import {Command} from '../public/command';
import {createStore, Migrate, Store} from '../base/store';
import {TabDescriptor} from '../public/tab';
import {
  LegacyDetailsPanel,
  TrackDescriptor,
  TrackManagerPublic,
} from '../public/track';
import {Workspace} from '../public/workspace';
import {EngineBase, EngineProxy} from '../trace_processor/engine';
import {Actions} from '../common/actions';
import {PluginManager} from './plugin_manager';
import {TrackManager} from '../common/track_manager';
import {CommandManager} from './command_manager';
import {Registry} from '../base/registry';
import {TabManager} from '../common/tab_registry';
import {Timeline} from '../frontend/timeline';
import {createEmptyState} from '../common/empty_state';
import {State} from '../common/state';
import {OmniboxManager} from '../frontend/omnibox_manager';
import {assertTrue} from '../base/logging';

// TODO this needs to be singleton not one per isntance, but then we want one
// per plugin

let globCtx: AppGlobalContext;

// The pseudo plugin id used for the core instance of AppImpl.
export const CORE_PLUGIN_ID = '__core__';

/**
 * Handles the global state of the ui, before a trace is loaded.
 * There is only one instance in total of this class per tab.
 */
class AppGlobalContext {
  readonly pluginMgr = new PluginManager(
    (pluginId: string) => new AppWithoutTraceImpl(this, pluginId),
  );
  readonly commandMgr = new CommandManager();
  readonly omniboxMgr = new OmniboxManager();
  readonly sidebarMenuItems = new Registry<SidebarMenuItem>((m) => m.commandId);

  // The most recently created trace context. Can be undefined before any trace
  // is loaded.
  private _currentTrace?: AppTraceContext;

  private constructor() {}

  static get instance() {
    if (globCtx === undefined) {
      globCtx = new AppGlobalContext();
    }
    return globCtx;
  }

  get currentTrace(): AppTraceContext | undefined {
    return this._currentTrace;
  }

  // Called by TraceController.
  setTrace(traceCtx: AppTraceContext) {
    this._currentTrace = traceCtx;
    // TODO is this the point where we should dispose all the AppImpl instances
    // for the previous trace?
  }
}

/**
 * Handles the per-trace state of the UI
 * There is an instance of this class per each trace loaded, and typically
 * between 0 and 1 instances in total (% brief moments while we swap traces).
 * 90% of the app state live here, including the Engine.
 * This is the underlying storage for AppImpl, which instead has one instance
 * per trace per plugin.
 */
class AppTraceContext {
  readonly gctx: AppGlobalContext;
  readonly engine: EngineBase;
  readonly traceInfo: TraceInfo;
  readonly trackMgr = new TrackManager();
  readonly tabMgr = new TabManager();
  readonly workspace = new Workspace('Default Workspace');
  readonly timeline: Timeline;

  // TODO(primiano): over time this state should be delete and its members moved
  // into this class.
  readonly store: Store<State>;

  constructor(
    gctx: AppGlobalContext,
    engine: EngineBase,
    traceInfo: TraceInfo,
  ) {
    this.gctx = gctx;
    this.engine = engine;
    this.traceInfo = traceInfo;
    this.store = createStore<State>(createEmptyState());
    const traceSpan = new TimeSpan(traceInfo.start, traceInfo.end);
    this.timeline = new Timeline(this.store, traceSpan);
  }
}

/*
 * Every plugin gets its own instance. This is how we keep track
 * what each plugin is doing and how we can blame issues on particular
 * plugins.
 * The instance exists for the whole duration a plugin is active.
 */
export class AppWithoutTraceImpl implements AppWithoutTrace, Disposable {
  protected gctx: AppGlobalContext;
  protected trash = new DisposableStack();
  protected alive = true;
  readonly pluginId: string;

  constructor(gctx: AppGlobalContext, pluginId: string) {
    this.gctx = gctx;
    this.pluginId = pluginId;
  }

  get plugins(): PluginManager {
    return this.gctx.pluginMgr;
  }

  get commands(): CommandManager {
    return this.gctx.commandMgr;
  }

  addSidebarMenuItem(menuItem: SidebarMenuItem): void {
    this.trash.use(this.gctx.sidebarMenuItems.register(menuItem));
  }

  createCoreInstanceForTrace(
    engine: EngineBase,
    traceInfo: TraceInfo,
  ): AppImpl {
    const traceCtx = new AppTraceContext(this.gctx, engine, traceInfo);
    this.gctx.setTrace(traceCtx);
    return new AppImpl(traceCtx, CORE_PLUGIN_ID);
  }

  get isAlive() {
    return this.alive;
  }

  appendToDisposableStack(d: Disposable) {
    this.trash.use(d);
  }

  [Symbol.dispose]() {
    this.trash.dispose();
    this.alive = false;
  }
}

/**
 * This implementation provides the plugin access to trace related resources,
 * such as the engine and the store. This exists for the whole duration a plugin
 * is active AND a trace is loaded.
 * There are N+1 instances of this for each trace, one for each plugin plus one
 * for the core.
 */
export class AppImpl extends AppWithoutTraceImpl implements App {
  protected ctx: AppTraceContext;
  readonly tracks: TrackManagerPublic;

  // This is not the original Engine base, rather an EngineProxy based on the
  // same engineBase.
  private engineProxy: EngineProxy;

  constructor(ctx: AppTraceContext, pluginId: string) {
    super(ctx.gctx, pluginId);
    this.ctx = ctx;
    this.gctx = ctx.gctx;
    this.engineProxy = ctx.engine.getProxy(this.pluginId);
    this.trash.use(this.engine);
    this.tracks = new TrackManagerWrapper(this);
  }

  // Creates an instance of App backed by the same AppTraceContext for another
  // plugin. This is effectively a way to "fork" the core instance and create
  // the N instances for plugins.
  createForPlugin(pluginId: string) {
    assertTrue(pluginId != CORE_PLUGIN_ID);
    return new AppImpl(this.ctx, pluginId);
  }

  get engine() {
    return this.engineProxy;
  }

  addSidebarMenuItem(menuItem: SidebarMenuItem): void {
    // Silently ignore if context is dead.
    if (!this.alive) return;

    this.trash.use(this.gctx.sidebarMenuItems.register(menuItem));
  }

  registerTab(desc: TabDescriptor): void {
    if (!this.alive) return;

    const unregister = this.ctx.tabMgr.registerTab(desc);
    this.trash.use(unregister);
  }

  addDefaultTab(uri: string): void {
    const remove = this.ctx.tabMgr.addDefaultTab(uri);
    this.trash.use(remove);
  }

  registerDetailsPanel(detailsPanel: LegacyDetailsPanel): void {
    if (!this.alive) return;

    const tabMan = this.ctx.tabMgr;
    const unregister = tabMan.registerLegacyDetailsPanel(detailsPanel);
    this.trash.use(unregister);
  }

  readonly tabs = {
    openQuery: (query: string, title: string) => {
      addQueryResultsTab({query, title});
    },

    showTab(uri: string): void {
      globals.dispatch(Actions.showTab({uri}));
    },

    hideTab(uri: string): void {
      globals.dispatch(Actions.hideTab({uri}));
    },
  };

  get timeline() {
    return this.ctx.timeline;
  }

  get workspace() {
    return this.ctx.workspace;
  }

  [Symbol.dispose]() {
    this.trash.dispose();
    this.alive = false;
  }

  mountStore<T>(migrate: Migrate<T>): Store<T> {
    return this.ctx.store.createSubStore(['plugins', this.pluginId], migrate);
  }

  get trace(): TraceInfo {
    return this.ctx.traceInfo;
  }

  get openerPluginArgs(): {[key: string]: unknown} | undefined {
    if (this.ctx.store.state.engine?.source.type !== 'ARRAY_BUFFER') {
      return undefined;
    }
    const pluginArgs = this.ctx.store.state.engine?.source.pluginArgs;
    return (pluginArgs ?? {})[this.pluginId];
  }

  async prompt(
    text: string,
    options?: PromptOption[] | undefined,
  ): Promise<string> {
    return this.gctx.omniboxMgr.prompt(text, options);
  }
}

// This is the deal with this wrapper. On one side we want to expose the public
// interface of TrackManagerPublic to plugins. Most of the functions come as-is
// from TrackManager, and we don't want to copy-paste them (hence the extends).
// OTOH we want to intercept some methods like registerTrack, to inject the
// pluginId and attach stuff to the AppImpl's disposable stack.
class TrackManagerWrapper extends TrackManager implements TrackManagerPublic {
  constructor(private app: AppImpl) {
    super();
  }

  registerTrack(trackDesc: TrackDescriptor): void {
    // Silently ignore if context is dead.
    if (!this.app.isAlive) return;

    const dispose = this.registerTrackImpl({
      ...trackDesc,
      pluginId: this.app.pluginId,
    });
    this.app.appendToDisposableStack(dispose);
  }

  registerTrackAndShowOnTraceLoad(track: TrackDescriptor): void {
    // Silently ignore if context is dead.
    if (!this.app.isAlive) return;

    this.registerTrack(track);
    const dispose = this.autoShowOnTraceLoad(track);
    this.app.appendToDisposableStack(dispose);
  }
}

let coreAppWithoutTrace: AppWithoutTraceImpl;
export function getCoreAppWithoutTrace(): AppWithoutTraceImpl {
  if (coreAppWithoutTrace === undefined) {
    coreAppWithoutTrace = new AppWithoutTraceImpl(
      AppGlobalContext.instance,
      CORE_PLUGIN_ID,
    );
  }
  return coreAppWithoutTrace;
}

const coreAppMap = new WeakMap<AppTraceContext, AppImpl>();

/**
 * Returns the AppImpl for the current trace, if any.
 * This should be used rarely, in most contexts the core App should be injected.
 */
export function getCoreApp(): App | undefined {
  const appTraceContext = AppGlobalContext.instance.currentTrace;
  if (appTraceContext === undefined) {
    return undefined;
  }
  let coreApp = coreAppMap.get(appTraceContext);
  if (coreApp === undefined) {
    coreApp = new AppImpl(appTraceContext, CORE_PLUGIN_ID);
    coreAppMap.set(appTraceContext, coreApp);
  }
  return coreApp;
}
