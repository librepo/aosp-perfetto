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
  PageHandlerCommonArgs,
  PageManager,
  PageWithTraceAttrs,
} from '../public/page';
import {ExactlyOne, exists} from '../base/utils';
import {TraceImpl} from './trace_impl';

export interface PageWithTraceImplAttrs extends PageWithTraceAttrs {
  trace: TraceImpl;
}

// Override the PageHandler type to allow also internal pages that take a
// TraceImpl rather than just a Trace object.
export type PageHandlerInternal = PageHandlerCommonArgs &
  ExactlyOne<{
    page: m.ComponentTypes<PageAttrs>;
    pageWithTrace:
      | m.ComponentTypes<PageWithTraceAttrs>
      | m.ComponentTypes<PageWithTraceImplAttrs>;
  }>;

export class PageManagerImpl implements PageManager {
  private readonly registry = new Registry<PageHandlerInternal>((x) => x.route);

  registerPage(pageHandler: PageHandlerInternal): Disposable {
    assertTrue(/^\/\w*$/.exec(pageHandler.route) !== null);
    // At least one (and only one) between page and pageWithTrace must be set.
    assertTrue(exists(pageHandler.page) !== exists(pageHandler.pageWithTrace));
    return this.registry.register(pageHandler);
  }

  getPageForRoute(route: string): PageHandlerInternal | undefined {
    return this.registry.tryGet(route);
  }
}
