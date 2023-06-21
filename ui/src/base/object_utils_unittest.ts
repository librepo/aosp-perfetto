// Copyright (C) 2023 The Android Open Source Project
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

import {lookupPath} from './object_utils';

test('lookupPath', () => {
  const nested = {baz: 'qux'};
  const object = {
    foo: {
      bar: [1, 2, 3],
    },
    baz: nested,
  };
  expect(lookupPath(object, ['foo', 'bar', 1])).toBe(2);
  expect(lookupPath(object, ['foo', 'bar', 2])).toBe(3);
  expect(lookupPath(object, ['foo', 'bar'])).toStrictEqual([1, 2, 3]);
  expect(lookupPath(object, ['foo'])).toStrictEqual({bar: [1, 2, 3]});
  expect(lookupPath(object, [])).toBe(object);
  expect(lookupPath(object, ['baz'])).toBe(nested);
});
