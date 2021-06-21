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

import {splitRoute} from './router';

test('null route broken into empty components', () => {
  const {page, subpage} = splitRoute();
  expect(page).toBeUndefined();
  expect(subpage).toBeUndefined();
});

test('empty route broken into empty components', () => {
  const {page, subpage} = splitRoute('');
  expect(page).toBeUndefined();
  expect(subpage).toBeUndefined();
});

test('invalid route broken into empty components', () => {
  const {page, subpage} = splitRoute('bla');
  expect(page).toBeUndefined();
  expect(subpage).toBeUndefined();
});

test('simple route has page defined', () => {
  const {page, subpage} = splitRoute('/record');
  expect(page).toBe('/record');
  expect(subpage).toBeUndefined();
});

test('simple route has both components defined', () => {
  const {page, subpage} = splitRoute('/record/memory');
  expect(page).toBe('/record');
  expect(subpage).toBe('memory');
});

test('route broken at first slash', () => {
  const {page, subpage} = splitRoute('/record/memory/otherstuff');
  expect(page).toBe('/record');
  expect(subpage).toBe('memory/otherstuff');
});
