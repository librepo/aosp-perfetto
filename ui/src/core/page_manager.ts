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
import {assertTrue} from '../base/logging';
import {Registry} from '../base/registry';
import {
  PageAttrs,
  PageHandler,
  PageManager,
  PageWithTraceAttrs,
} from '../public/page';
import {Router} from './router';
import {TraceImpl} from './trace_impl';

export type PageWithTraceImplAttrs = PageWithTraceAttrs<TraceImpl>;

export class PageManagerImpl implements PageManager {
  private readonly registry = new Registry<PageHandler>((x) => x.route);

  registerPage(pageHandler: PageHandler): Disposable {
    assertTrue(/^\/\w*$/.exec(pageHandler.route) !== null);
    return this.registry.register(pageHandler);
  }

  getPageForRoute(route: string): PageHandler | undefined {
    return this.registry.tryGet(route);
  }

  // Called by index.ts upon the main frame redraw callback.
  renderPageForCurrentRoute(): m.Vnode<PageAttrs> {
    const route = Router.parseFragment(location.hash);
    const subpage = route.subpage;
    let handler = this.registry.tryGet(route.page);
    if (handler === undefined) {
      handler = this.registry.get('/');
    }
    return m(handler.page, {subpage});
  }
}
