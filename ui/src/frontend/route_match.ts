// Copyright (C) 2021 The Android Open Source Project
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
import {PageAttrs} from './pages';

export class RouteMatch {
  constructor(
      private _defaultRoute: string,
      private routes: Map<string, m.Component<PageAttrs>>) {
    if (!(routes.has(_defaultRoute))) {
      throw Error('routes must define a component for defaultRoute.');
    }
  }

  getOrDefault(fullRoute: string|null) {
    const {page} = breakRoute(fullRoute);
    if (!fullRoute || !page || !this.routes.has(page)) {
      return this.routes.get(this._defaultRoute)!;
    }
    return this.routes.get(page)!;
  }

  routeOrDefault(fullRoute: string|null) {
    const {page} = breakRoute(fullRoute);
    if (!fullRoute || !page || !this.routes.has(page)) {
      return this._defaultRoute;
    }
    return fullRoute;
  }

  has(fullRoute: string|null) {
    const {page} = breakRoute(fullRoute);
    return page && this.routes.has(page);
  }

  get defaultRoute() {
    return this._defaultRoute;
  }
}


export function breakRoute(route: string|null) {
  if (route == null) return {};
  const breakingPoint = route.substring(1).indexOf('/');
  if (breakingPoint === -1) {
    return {page: route};
  }
  return {
    page: route.substring(0, breakingPoint + 1),
    subpage: route.substring(breakingPoint + 2)
  };
}
