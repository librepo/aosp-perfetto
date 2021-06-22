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
import {Analytics} from './analytics';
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
   * Parses and returns the current route string from |window.location.hash|.
   * May return routes that are not defined in |this.routes|.
   */
  getRouteFromHash(): string {
    const prefixLength = ROUTE_PREFIX.length;
    const hash = window.location.hash;

    // Do not try to parse route if prefix doesn't match.
    if (hash.substring(0, prefixLength) !== ROUTE_PREFIX) return '';

    return hash.split('?')[0].substring(prefixLength);
  }

  /**
   * Sets |route| on |window.location.hash|. If |route| if not defined in
   * |this.routes|, dispatches a navigation to |this.defaultRoute|.
   */
  setRouteOnHash(route: string) {
    history.pushState(undefined, "", ROUTE_PREFIX + route);
    this.logging.updatePath(route);

    if (!this.resolveOrDefault(route).routeFound) {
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
    this.dispatch(Actions.navigate({
      route: this.resolveOrDefault(this.getRouteFromHash()).completePageName
    }));
    // TODO(dproy): Handle case when new route has a permalink.
  }

  /**
   * Returns the component for given |route|. If |route| is not defined, returns
   * component of |this.defaultRoute|.
   */
  resolve(route?: string): m.Vnode<PageAttrs> {
    const attributes = {subpage: this.resolveOrDefault(route).subpageName} as
        PageAttrs;
    return m(this.resolveOrDefault(route).component, attributes);
  }

  /**
   * Parses a given URL and returns the full page name, the subpage section of
   * it, the react component attached to the main page and a boolean indicating
   * if a route was found.
   */
  private resolveOrDefault(fullRoute?: string) {
    let page, subpage;
    if (fullRoute !== undefined && fullRoute !== '' &&
        fullRoute.startsWith('/')) {
      const splittingPoint = fullRoute.substring(1).indexOf('/') + 1;
      if (splittingPoint === 0) {
        page = fullRoute;
      } else {
        page = fullRoute.substring(0, splittingPoint);
        subpage = fullRoute.substring(splittingPoint + 1);
      }
    }

    if (!fullRoute || !page || !this.routes.has(page)) {
      return {
        completePageName: this.defaultRoute,
        component: this.routes.get(this.defaultRoute)!,
        routeFound: false
      };
    }
    return {
      completePageName: fullRoute,
      subpageName: subpage,
      component: this.routes.get(page)!,
      routeFound: true
    };
  }

  static param(key: string) {
    const hash = window.location.hash;
    const paramStart = hash.indexOf('?');
    if (paramStart === -1) return undefined;
    return m.parseQueryString(hash.substring(paramStart))[key];
  }
}
