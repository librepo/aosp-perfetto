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
import {Actions, DeferredAction} from '../common/actions';
import {Analytics} from '../frontend/analytics';
import {PageAttrs} from './pages';

export const ROUTE_PREFIX = '#!';

export class Router {
  constructor(
      private defaultRoute: string,
      private routes: Map<string, m.Component<PageAttrs>>,
      private dispatch: (a: DeferredAction) => void,
      private logging: Analytics) {
    if (!routes.has(defaultRoute)) {
      throw Error('routes must define a component for defaultRoute.');
    }
    window.onhashchange = () => this.navigateToCurrentHash();
  }

  /**
   * Returns the full fragment from from |window.location.hash|,
   * including the route and parameters.
   */
  getFullRouteFromHash(): string {
    const prefixLength = ROUTE_PREFIX.length;
    const hash = window.location.hash;

    // Do not try to parse route if prefix doesn't match.
    if (hash.substring(0, prefixLength) !== ROUTE_PREFIX) return '';

    return hash.substring(prefixLength);
  }

  /**
   * Parses and returns the current route string from |window.location.hash|.
   * May return routes that are not defined in |this.routes|.
   */
  getRouteFromHash(): string {
    return this.getFullRouteFromHash().split('?')[0];
  }

  /**
   * Sets |route| on |window.location.hash|. If |route| if not defined in
   * |this.routes|, dispatches a navigation to |this.defaultRoute|.
   *
   * The route will look like:
   * "#!/viewer?trace_id=65b6deba-6cf5-7fb4-c24b-96f3e001996e"
   */
  setRouteOnHash(route: string, argsString = '') {
    history.pushState(undefined, '', ROUTE_PREFIX + route + argsString);
    this.logging.updatePath(route);

    if (!this.hasRoute(route)) {
      console.info(
          `Route ${route} not known redirecting to ${this.defaultRoute}.`);
      this.dispatch(Actions.navigate({route: this.defaultRoute}));
    }
  }

  /**
   * Dispatches navigation action to |this.getRouteFromHash()| if that is
   * defined in |this.routes|, otherwise to |this.defaultRoute|.
   */
  navigateToCurrentHash() {
    this.dispatch(Actions.navigate(
        {route: this.getRouteOrDefault(this.getRouteFromHash())}));
    // TODO(dproy): Handle case when new route has a permalink.
  }

  /**
   * This is used after a page is loaded after being discarded by the browser.
   * It will make sure the url will look like:
   * "#!/viewer?trace_id=65b6deba-6cf5-7fb4-c24b-96f3e001996e"
   * instead of
   * "#!/viewer"
   */
  addFragmentArgumentsToState() {
    const traceUuid = this.getArgs().get('trace_id');
    if (!traceUuid) return;
    this.dispatch(Actions.setTraceUuid({traceUuid}));
  }

  /**
   * Returns the component for given |route|. If |route| is not defined, returns
   * component of |this.defaultRoute|.
   */
  resolve(route?: string): m.Vnode<PageAttrs> {
    const attributes = {subpage: splitRoute(route).subpage} as PageAttrs;
    return m(this.getComponentOrDefault(route), attributes);
  }

  /**
   * Extracts the parameters from |window.location.hash| and puts them in a map.
   */
  getArgs(): Map<string, string> {
    const hash = window.location.hash;
    const argsPart =
        hash.indexOf('?') === -1 ? '' : hash.substring(hash.indexOf('?') + 1);
    const params = new Map<string, string>();
    (new URLSearchParams(argsPart)).forEach((value, key) => {
      params.set(key, value);
    });
    return params;
  }

  static param(key: string) {
    const hash = window.location.hash;
    const paramStart = hash.indexOf('?');
    if (paramStart === -1) return undefined;
    return m.parseQueryString(hash.substring(paramStart))[key];
  }

  private getComponentOrDefault(fullRoute?: string) {
    const {page} = splitRoute(fullRoute);
    if (!fullRoute || !page || !this.routes.has(page)) {
      return this.routes.get(this.defaultRoute)!;
    }
    return this.routes.get(page)!;
  }

  private getRouteOrDefault(fullRoute: string) {
    const {page} = splitRoute(fullRoute);
    if (!fullRoute || !page || !this.routes.has(page)) {
      return this.defaultRoute;
    }
    return fullRoute;
  }

  private hasRoute(fullRoute: string) {
    const {page} = splitRoute(fullRoute);
    return page && this.routes.has(page);
  }
}

export function splitRoute(route?: string) {
  if (route === undefined || route === '' || !route.startsWith('/')) return {};
  const splittingPoint = route.substring(1).indexOf('/') + 1;
  if (splittingPoint === 0) {
    return {page: route};
  }
  return {
    page: route.substring(0, splittingPoint),
    subpage: route.substring(splittingPoint + 1)
  };
}
