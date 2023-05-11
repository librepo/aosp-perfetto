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

import {
  search,
  searchEq,
  searchRange,
  searchSegment,
  searchWithPred,
} from './binary_search';

test('binarySearch', () => {
  expect(search(Float64Array.of(), 100)).toEqual(-1);
  expect(search(Float64Array.of(42), 42)).toEqual(0);
  expect(search(Float64Array.of(42), 43)).toEqual(0);
  expect(search(Float64Array.of(42), 41)).toEqual(-1);
  expect(search(Float64Array.of(42, 43), 42)).toEqual(0);
  expect(search(Float64Array.of(42, 43), 43)).toEqual(1);
  expect(search(Float64Array.of(42, 43), 44)).toEqual(1);
  expect(search(Float64Array.of(42, 43, 44), 41)).toEqual(-1);
  expect(search(Float64Array.of(42, 43, 44), 42)).toEqual(0);
  expect(search(Float64Array.of(42, 43, 44), 43)).toEqual(1);
  expect(search(Float64Array.of(42, 43, 44), 44)).toEqual(2);
  expect(search(Float64Array.of(42, 43, 44), 45)).toEqual(2);
});

test('searchEq', () => {
  expect(searchEq([], 100)).toEqual([0, 0]);
  expect(searchEq([42], 41)).toEqual([0, 0]);
  expect(searchEq([42], 42)).toEqual([0, 1]);
  expect(searchEq([42], 43)).toEqual([1, 1]);
  expect(searchEq([42, 44], 42)).toEqual([0, 1]);
  expect(searchEq([42, 42], 42)).toEqual([0, 2]);
  expect(searchEq([41, 43], 42)).toEqual([1, 1]);
});

test('searchRange', () => {
  expect(searchRange([], 100)).toEqual([0, 0]);
  expect(searchRange([42], 41)).toEqual([0, 0]);
  expect(searchRange([42], 42)).toEqual([0, 1]);
  expect(searchRange([42], 43)).toEqual([0, 1]);

  expect(searchRange([39, 41], 38)).toEqual([0, 0]);
  expect(searchRange([39, 41], 39)).toEqual([0, 1]);
  expect(searchRange([39, 41], 40)).toEqual([0, 1]);
  expect(searchRange([39, 41], 41)).toEqual([1, 2]);
  expect(searchRange([39, 41], 42)).toEqual([1, 2]);

  expect(searchRange([38, 40, 40, 40, 42], 39)).toEqual([0, 1]);
  expect(searchRange([38, 40, 40, 40, 42], 40)).toEqual([1, 4]);
  expect(searchRange([38, 40, 40, 40, 42], 41)).toEqual([3, 4]);
});

test('searchSegment', () => {
  expect(searchSegment(Float64Array.of(), 100)).toEqual([-1, -1]);
  expect(searchSegment(Float64Array.of(42), 41)).toEqual([-1, 0]);
  expect(searchSegment(Float64Array.of(42), 42)).toEqual([0, -1]);
  expect(searchSegment(Float64Array.of(42), 43)).toEqual([0, -1]);
  expect(searchSegment(Float64Array.of(42, 44), 42)).toEqual([0, 1]);
});

describe('searchWithPred()', () => {
  const even = [1, 2, 3, 6, 9, 10];
  const odd = [1, 2, 3, 6, 9, 10, 11];
  it('returns first element when pred matches all', () => {
    expect(searchWithPred(even, (_x) => true)).toStrictEqual([-1, 0]);
    expect(searchWithPred(odd, (_x) => true)).toStrictEqual([-1, 0]);
  });
  it('returns various elements', () => {
    expect(searchWithPred(even, (x) => x >= 1)).toStrictEqual([-1, 0]);
    expect(searchWithPred(even, (x) => x >= 2)).toStrictEqual([0, 1]);
    expect(searchWithPred(even, (x) => x >= 3)).toStrictEqual([1, 2]);
    expect(searchWithPred(even, (x) => x >= 6)).toStrictEqual([2, 3]);
    expect(searchWithPred(even, (x) => x >= 9)).toStrictEqual([3, 4]);
    expect(searchWithPred(even, (x) => x >= 10)).toStrictEqual([4, 5]);

    expect(searchWithPred(odd, (x) => x >= 1)).toStrictEqual([-1, 0]);
    expect(searchWithPred(odd, (x) => x >= 2)).toStrictEqual([0, 1]);
    expect(searchWithPred(odd, (x) => x >= 3)).toStrictEqual([1, 2]);
    expect(searchWithPred(odd, (x) => x >= 6)).toStrictEqual([2, 3]);
    expect(searchWithPred(odd, (x) => x >= 9)).toStrictEqual([3, 4]);
    expect(searchWithPred(odd, (x) => x >= 10)).toStrictEqual([4, 5]);
    expect(searchWithPred(odd, (x) => x >= 11)).toStrictEqual([5, 6]);
  });
  it('returns -1 when no elements match', () => {
    expect(searchWithPred(even, (_x) => false)).toStrictEqual([5, -1]);
    expect(searchWithPred(odd, (_x) => false)).toStrictEqual([6, -1]);
  });
  it('returns -1 when array is empty', () => {
    expect(searchWithPred([], (_x) => true)).toStrictEqual([-1, -1]);
  });
  it('can search in a number TypedArray', () => {
    const array = new Uint32Array(10);
    for (let i = 0; i < array.length; ++i) {
      array[i] = i;
    }
    expect(searchWithPred(array, (x: number) => x >= 5)).toStrictEqual([4, 5]);
  });
  it('can search in a bigint TypedArray', () => {
    const array = new BigInt64Array(10);
    for (let i = 0; i < array.length; ++i) {
      array[i] = BigInt(i);
    }
    expect(searchWithPred(array, (x: bigint) => x >= 5)).toStrictEqual([4, 5]);
  });
});
