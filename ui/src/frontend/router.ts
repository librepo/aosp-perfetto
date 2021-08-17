// Copyright (C) 2018 The Android Open Source Project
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

import * as m from 'mithril';
import {Component} from 'mithril';

import {maybeLoadCachedTrace} from '../common/cache_manager';

import {globals} from './globals';
import {PageAttrs} from './pages';

export const ROUTE_PREFIX = '#!';

/*
 * This interface parses and breaks down the URL hash. For instance, it will
 * represent the following hash:
 * '#!/record/gpu?trace_id=00000000-0000-0000-e16f-62932918bba4'
 * Like this:
 * { page: '/record', subpage: '/gpu', {trace_id:
 * '00000000-0000-0000-e16f-62932918bba4'}}
 */
interface Route {
  page: string;
  subpage: string;
  args: {[key: string]: string};
}

export class Router {
  private readonly recentChanges: number[] = [];
  private readonly defaultComponent: Component;
  constructor(
      defaultRoute: string,
      private routes: Map<string, m.Component<PageAttrs>>) {
    const defaultComponent = routes.get(defaultRoute);
    if (!defaultComponent) {
      throw Error('routes must define a component for defaultRoute.');
    }
    this.defaultComponent = defaultComponent;

    window.onhashchange = ({oldURL}: HashChangeEvent) =>
        this.onHashChange(oldURL);
  }

  /**
   * Reconstructs the url when the traceUuid has changed. It:
   * a) appends the traceUuid to the URL
   * '#!/viewer' -> '#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3'
   * '' -> '#!?trace_id=00000000-0000-0000-4715-feb52f0aafb3'
   * b) replaces the old traceUuid with it
   * '#!/viewer?trace_id=76c25a80-25dd-1eb7-2246-d7b3c7a10f91' ->
   * '#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3'
   */
  incorporateUuidIntoUrl(newUuid: string) {
    const route = Router.parseFragment();
    const hadUuid = 'trace_id' in route.args;
    route.args['trace_id'] = newUuid;
    const newHash = ROUTE_PREFIX + route.page + route.subpage + '?' +
        m.buildQueryString(route.args);
    /*
     * If the old url contains a uuid(case a), we want it to remain in
     * history, because the old url will point to a distinct page(with a
     * distinct trace opened). If however the old url does not contain a
     * uuid(case b), we don't want it in history because the old url will
     * point to the same page(with the same trace opened).
     */
    if (hadUuid) {
      window.location.hash = newHash;
    } else {
      const newUrl = window.location.hash ?
          window.location.href.replace(window.location.hash, newHash) :
          window.location.href + newHash;
      window.location.replace(newUrl);
    }
  }

  /**
   * Returns the component for the current route in the URL.
   * If no route matches the URL, returns a component corresponding to
   * |this.defaultRoute|.
   */
  resolve(): m.Vnode<PageAttrs> {
    const route = Router.parseFragment();
    let component = this.routes.get(route.page);
    if (component === undefined) {
      component = this.defaultComponent;
    }
    return m(component, {subpage: route.subpage} as PageAttrs);
  }

  /*
   * The method receives a hash and only navigates to it if we are not already
   * on that page. This is to avoid redundant history entries.
   *
   * For instance, we will not navigate from:
   * '#!/viewer?trace_id=00000000-0000-0000-e16f-62932918bba4'
   * to
   * '#!/viewer'
   */
  static navigate(newHash: string) {
    if (Router.parseFragment().page !== Router.parseFragment(newHash).page) {
      window.location.hash = newHash;
    }
  }

  static param(key: string) {
    return Router.paramFromUrl(key, window.location.href);
  }

  static paramFromUrl(key: string, url: string) {
    const hashStartPos = url.indexOf('#');
    if (hashStartPos === -1) {
      return undefined;
    }
    return Router.parseFragment(url.substring(hashStartPos)).args[key];
  }

  /*
   * For a given fragment, it will return the main page, the subpage and a map
   * of arguments. Sample input:
   * '#!/record/gpu?trace_id=00000000-0000-0000-e16f-62932918bba4'
   * Sample output:
   * { page: '/record', subpage: '/gpu', {trace_id:
   * '00000000-0000-0000-e16f-62932918bba4'}}
   */
  private static parseFragment(hash: string = window.location.hash): Route {
    const prefixLength = ROUTE_PREFIX.length;
    let route = '';
    if (hash.startsWith(ROUTE_PREFIX)) {
      route = hash.substring(prefixLength).split('?')[0];
    }

    let page = route;
    let subpage = '';
    const splittingPoint = route.indexOf('/', 1);
    if (splittingPoint > 0) {
      page = route.substring(0, splittingPoint);
      subpage = route.substring(splittingPoint);
    }

    const argsStart = hash.indexOf('?');
    const args =
        argsStart === -1 ? {} : m.parseQueryString(hash.substring(argsStart));

    return {page, subpage, args};
  }

  /*
   * Hash change cases are documented below.
   * '->' means we navigate to another page either by click some button in the
   *      UI or by pasting a new URL in the search bar.
   * '<-' means we go back by pressing the browser back button.
   * 'NOTHING' means a different website or an empty browser tab.
   *
   * 1. NOTHING -> page without uuid
   *  - no effect (except redrawing)
   * 2. NOTHING -> page with uuid
   *  - no effect (except redrawing)
   * 3. page without uuid -> page with uuid
   *  - 'incorporateUuidIntoUrl' will update the URL
   *  - no effect (except redrawing)
   * 4. page with uuid1 -> page with uuid2
   *  a) If the user pastes a url with a new uuid:
   *  - load the new trace (uuid2)
   *  b) If the user clicks on 'Open trace file':
   *  - no effect (except redrawing), because the trace is already loaded
   * 5. page with uuid -> page without uuid
   *  - append the existing uuid
   * 6. page without uuid <- page with uuid
   *  - append the existing uuid
   * 7. page with uuid1 <- page with uuid2
   *  - load the previous trace (uuid1)
   * 8. landing page <- page with uuid
   *  - append '#!'
   *  - append the existing uuid
   */
  private async onHashChange(oldURL: string) {
    const now = Date.now();
    // If we have more than 10 calls in the last second, we throw an error.
    while (this.recentChanges.length > 0 &&
           now - this.recentChanges[0] > 1000) {
      this.recentChanges.shift();
    }
    this.recentChanges.push(now);
    if (this.recentChanges.length > 10) {
      throw new Error(
          'Attempted to change the URL more than 10 times in a second.');
    }

    const newUuid = Router.param('trace_id');
    const oldUuid = Router.paramFromUrl('trace_id', oldURL);
    if (!newUuid && oldUuid) {
      /* Cases 5, 6 and 8.
       * If the new page doesn't have a uuid, reconstruct the url.
       */
      this.incorporateUuidIntoUrl(oldUuid);
      return;
    }

    /* Cases 4a and 7.
     * We load the trace if the URL's uuid is different from the one stored in
     * the state. This will handle the cases when:
     * - the user clicks 'Back'
     * - the user pastes a url with a new uuid
     * However this will not include the case when the user opens a new trace
     * from 'Open trace file' because state.traceUuid will be synced with
     * newUuid in the trace_controller, prior to reaching this logic.
     */
    if (newUuid && oldUuid && newUuid !== globals.state.traceUuid) {
      await maybeLoadCachedTrace(newUuid);
    }

    // We ask for a redraw to potentially display a new component.
    globals.rafScheduler.scheduleFullRedraw();
  }
}
