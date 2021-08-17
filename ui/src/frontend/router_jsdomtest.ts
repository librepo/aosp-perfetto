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
import {PageAttrs} from './pages';
import {Router} from './router';

const mockComponent = {
  view() {}
};

beforeEach(() => {
  window.location.hash = '';
});

test('Default route must be defined', () => {
  const routes = new Map<string, m.Component<PageAttrs>>();
  routes.set('/b', mockComponent);
  expect(() => new Router('/a', routes)).toThrow();
});

test('Resolves empty route to default component', () => {
  const routes = new Map<string, m.Component<PageAttrs>>();
  routes.set('/a', mockComponent);
  const router = new Router('/a', routes);
  window.location.hash = '';
  expect(router.resolve().tag).toBe(mockComponent);
});

test('Resolves subpage route to component of main page', () => {
  const nonDefaultComponent = {view() {}};
  const routes = new Map<string, m.Component<PageAttrs>>();
  routes.set('/', mockComponent);
  routes.set('/a', nonDefaultComponent);
  const router = new Router('/', routes);
  window.location.hash = '#!/a/subpage';
  expect(router.resolve().tag).toBe(nonDefaultComponent);
  expect(router.resolve().attrs.subpage).toBe('/subpage');
});

test('Pass empty subpage if not found in URL', () => {
  const nonDefaultComponent = {view() {}};
  const routes = new Map<string, m.Component<PageAttrs>>();
  routes.set('/', mockComponent);
  routes.set('/a', nonDefaultComponent);
  const router = new Router('/', routes);
  window.location.hash = '#!/a';
  expect(router.resolve().tag).toBe(nonDefaultComponent);
  expect(router.resolve().attrs.subpage).toBe('');
});

test('No effect if the uuid is already in the hash', () => {
  window.location.hash =
      '#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3';
  const routes = new Map<string, m.Component<PageAttrs>>();
  routes.set('/', mockComponent);
  // const router = new Router('/', routes);
  // router.incorporateUuidIntoUrl('00000000-0000-0000-4715-feb52f0aafb3');
  expect(window.location.hash)
      .toEqual('#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3');
});

test('Adds the uuid if not present in the hash', () => {
  window.location.hash = '#!/viewer';
  const routes = new Map<string, m.Component<PageAttrs>>();
  routes.set('/', mockComponent);
  // const router = new Router('/', routes);
  // router.incorporateUuidIntoUrl('00000000-0000-0000-4715-feb52f0aafb3');
  expect(window.location.hash)
      .toEqual('#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3');
});

test('Replaces the uuid if different from existing one', () => {
  window.location.hash =
      '#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3';
  const routes = new Map<string, m.Component<PageAttrs>>();
  routes.set('/', mockComponent);
  // const router = new Router('/', routes);
  // router.incorporateUuidIntoUrl('00000000-0000-0000-e16f-62932918bba4');
  expect(window.location.hash)
      .toEqual('#!/viewer?trace_id=00000000-0000-0000-e16f-62932918bba4');
});

test('Navigates if on a different page', () => {
  window.location.hash =
      '#!/record/cpu?trace_id=00000000-0000-0000-4715-feb52f0aafb3';
  Router.navigate('#!/viewer');
  expect(window.location.hash).toEqual('#!/viewer');
});

test('Does not navigate if on the same page', () => {
  window.location.hash =
      '#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3';
  Router.navigate('#!/viewer');
  expect(window.location.hash)
      .toEqual('#!/viewer?trace_id=00000000-0000-0000-4715-feb52f0aafb3');
});

// test('Params parsing', () => {
//   const url = 'http://localhost/#!/foo?a=123&b=42&c=a?b?c';
//   window.history.pushState({}, '', url);

//   expect(Router.param('a')).toBe('123');
//   expect(Router.param('b')).toBe('42');
//   expect(Router.param('c')).toBe('a?b?c');
//   expect(Router.paramFromUrl('a', url)).toBe('123');
//   expect(Router.paramFromUrl('b', url)).toBe('42');
//   expect(Router.paramFromUrl('c', url)).toBe('a?b?c');
// });
