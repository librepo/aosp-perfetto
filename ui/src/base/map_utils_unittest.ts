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

import {mapsEqual} from './map_utils';

test('map_utils.equalMaps', () => {
  expect(
      mapsEqual(
          new Map([['a', 'x'], ['b', 'y']]), new Map([['a', 'x'], ['b', 'y']])))
      .toBe(true);
});

test('map_utils.unequalMaps', () => {
  expect(
      mapsEqual(
          new Map([['a', 'x'], ['b', 'y']]), new Map([['a', 'x'], ['b', 'x']])))
      .toBe(false);
});

test('map_utils.undefinedElements', () => {
  expect(mapsEqual(new Map([['a', undefined]]), new Map([['b', undefined]])))
      .toBe(false);
});
