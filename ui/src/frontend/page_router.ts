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

import m from 'mithril';
import {Page, PageAttrs, PageWithoutTrace} from './pages';
import {globals} from './globals';
import {getAppForCore} from '../common/plugins';
import {Route, Router} from './router';

const DEFAULT_ROUTE = '/';

export interface RoutesMap {
  [key: string]: Page | PageWithoutTrace;
}

/**
 *
 * This router does two things:
 * 1) Maps fragment paths (#!/page/subpage) to Mithril components.
 * The route map is passed to the ctor and is later used when calling the
 * resolve() method.
 *
 * 2) Handles the (optional) args, e.g. #!/page?arg=1&arg2=2.
 * Route args are carry information that is orthogonal to the page (e.g. the
 * trace id).
 * local_cache_key has some special treatment: once a URL has a local_cache_key,
 * it gets automatically appended to further navigations that don't have one.
 * For instance if the current url is #!/viewer?local_cache_key=1234 and a later
 * action (either user-initiated or code-initited) navigates to #!/info, the
 * rotuer will automatically replace the history entry with
 * #!/info?local_cache_key=1234.
 * This is to keep propagating the trace id across page changes, for handling
 * tab discards (b/175041881).
 *
 * This class does NOT deal with the "load a trace when the url contains ?url=
 * or ?local_cache_key=". That logic lives in trace_url_handler.ts, which is
 * triggered by Router.onRouteChanged().
 */
export class PageRouter {
  private readonly recentChanges: number[] = [];
  private routes: RoutesMap;
  private defaultRoute: PageWithoutTrace;

  // frontend/index.ts calls maybeOpenTraceFromRoute() + redraw here.
  // This event is decoupled for testing and to avoid circular deps.
  onRouteChanged: (route: Route) => void = () => {};

  constructor(routes: RoutesMap) {
    this.routes = routes;
    const defaultRoute = routes[DEFAULT_ROUTE];
    if (defaultRoute === undefined || defaultRoute.requiresTrace) {
      throw Error('The default route must exist and not require a trace');
    }
    this.defaultRoute = defaultRoute as PageWithoutTrace;
    window.onhashchange = (e: HashChangeEvent) => this.onHashChange(e);
    const route = Router.parseUrl(window.location.href);
    this.onRouteChanged(route);
  }

  private onHashChange(e: HashChangeEvent) {
    this.crashIfLivelock();

    const oldRoute = Router.parseUrl(e.oldURL);
    const newRoute = Router.parseUrl(e.newURL);

    if (
      newRoute.args.local_cache_key === undefined &&
      oldRoute.args.local_cache_key
    ) {
      // Propagate `local_cache_key across` navigations. When a trace is loaded,
      // the URL becomes #!/viewer?local_cache_key=123. `local_cache_key` allows
      // reopening the trace from cache in the case of a reload or discard.
      // When using the UI we can hit "bare" links (e.g. just '#!/info') which
      // don't have the trace_uuid:
      // - When clicking on an <a> element from the sidebar.
      // - When the code calls Router.navigate().
      // - When the user pastes a URL from docs page.
      // In all these cases we want to keep propagating the `local_cache_key`.
      // We do so by re-setting the `local_cache_key` and doing a
      // location.replace which overwrites the history entry (note
      // location.replace is NOT just a String.replace operation).
      newRoute.args.local_cache_key = oldRoute.args.local_cache_key;
    }

    const args = m.buildQueryString(newRoute.args);
    let normalizedFragment = `#!${newRoute.page}${newRoute.subpage}`;
    if (args.length) {
      normalizedFragment += `?${args}`;
    }
    if (newRoute.fragment) {
      normalizedFragment += `#${newRoute.fragment}`;
    }

    if (!e.newURL.endsWith(normalizedFragment)) {
      location.replace(normalizedFragment);
      return;
    }

    this.onRouteChanged(newRoute);
  }

  // Returns the component for the current route in the URL.
  // If no route matches the URL, returns a component corresponding to
  // |this.defaultRoute|.
  resolve(): m.Child {
    // TODO(primiano): this is a gross hack (see comments in plugins.ts) and
    // in the next CLs we should just have a global instance of AppImpl rather
    // than all these lookups.
    const engConfig = globals.getCurrentEngine();
    const engine = engConfig && globals.engines.get(engConfig.id);
    const app = engine ? getAppForCore(engine) : undefined;

    const route = Router.parseFragment(location.hash);
    const attrs = {subpage: route.subpage, app};

    const page = this.routes[route.page];
    if (page === undefined) {
      return m(this.defaultRoute, attrs);
    }

    if (!page.requiresTrace) {
      return m(page, attrs);
    }

    if (attrs.app !== undefined) {
      return m(page, attrs as PageAttrs);
    }

    // If we got here the rotue requires a page but no trace is loaded.
    return m(this.defaultRoute, attrs);
  }

  // Throws if EVENT_LIMIT onhashchange events occur within WINDOW_MS.
  private crashIfLivelock() {
    const WINDOW_MS = 1000;
    const EVENT_LIMIT = 20;
    const now = Date.now();
    while (
      this.recentChanges.length > 0 &&
      now - this.recentChanges[0] > WINDOW_MS
    ) {
      this.recentChanges.shift();
    }
    this.recentChanges.push(now);
    if (this.recentChanges.length > EVENT_LIMIT) {
      throw new Error('History rewriting livelock');
    }
  }
}
