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

import {lookupPath, setPath, shallowEquals} from './object_utils';

describe('lookupPath', () => {
  const nested = {quux: 'qux'};
  const value = {
    foo: {
      bar: [1, 2, 3],
    },
    baz: nested,
  };

  test('happy path', () => {
    expect(lookupPath(value, ['foo', 'bar', 1])).toBe(2);
    expect(lookupPath(value, ['foo', 'bar', 2])).toBe(3);
    expect(lookupPath(value, ['foo', 'bar'])).toEqual([1, 2, 3]);
    expect(lookupPath(value, ['foo'])).toEqual({bar: [1, 2, 3]});
    expect(lookupPath(value, [])).toBe(value);
    expect(lookupPath(value, ['baz'])).toBe(nested);
  });

  it('returns undefined when target node is missing', () => {
    // value.quux does not exist so we expect undefined to be returned
    expect(lookupPath(value, ['quux'])).toBe(undefined);
  });

  it('throws error when path node(s) are missing', () => {
    // value.quux does not exist, so accessing value.quux.corge is an error.
    expect(() => {
      lookupPath(value, ['quux', 'corge']);
    }).toThrowError(TypeError);
  });
});

describe('setPath', () => {
  const nested = {quux: 'qux'};
  const value = {
    foo: {
      bar: [1, 2, 3],
    },
    baz: nested,
  };

  test('happy path', () => {
    setPath(value, ['foo', 'bar', 1], 10);
    expect(value).toEqual({
      foo: {
        bar: [1, 10, 3],
      },
      baz: nested,
    });
  });

  it('appends node when target node is missing', () => {
    setPath(value, ['quux'], 'abc');
    expect((value as unknown as {quux: string})['quux']).toBe('abc');
  });

  it('throws when path node(s) are missing', () => {
    // value.quux does not exist, so setting value.quux.corge is an error.
    expect(() => {
      setPath(value, ['quux', 'corge'], 'abc');
    }).toThrowError(TypeError);
  });

  it('throws when path is empty', () => {
    expect(() => {
      setPath(value, [], 'abc');
    }).toThrowError(TypeError);
  });
});

test('shallowEquals', () => {
  const one = 1;
  const foo = 'Foo!';
  const nestedFoo = {
    foo,
  };
  const nestedFooDupe = {
    foo,
  };

  expect(shallowEquals({}, {})).toBe(true);
  expect(shallowEquals({one}, {})).toBe(false);
  expect(shallowEquals({}, {one})).toBe(false);
  expect(shallowEquals({one}, {one})).toBe(true);
  expect(shallowEquals({nestedFoo}, {nestedFoo})).toBe(true);
  expect(shallowEquals({nestedFoo}, {nestedFooDupe})).toBe(false);
});
