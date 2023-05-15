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

type Numerical = number|bigint;
type BoolPred<T extends Numerical> = (t: T) => boolean;
type CmpPred<T extends Numerical> = (t: T) => Numerical;
type Range = [number, number];

function makeBoolPred<T extends Numerical>(needle: T|BoolPred<T>): BoolPred<T> {
  if (typeof needle === 'function') {
    // Type assertion required because we only know that needle is a function
    // and TS is not able to narrow down the type.
    return needle as BoolPred<T>;
  } else {
    return (x: T) => needle >= x;
  }
}

function makeCmpPred<T extends Numerical>(needle: T|CmpPred<T>): CmpPred<T> {
  if (typeof needle === 'function') {
    // Type assertion required because we only know that needle is a function
    // and TS is not able to narrow down the type.
    return needle as CmpPred<T>;
  } else {
    return (x: T) => x - needle;
  }
}

function searchImpl<T extends Numerical>(
    haystack: ArrayLike<T>, needle: T|BoolPred<T>, i: number, j: number):
    number {
  const pred = makeBoolPred(needle);
  if (i === j) return -1;
  if (i + 1 === j) {
    return pred(haystack[i]) ? i : -1;
  }

  const mid = Math.floor((j - i) / 2) + i;
  const midValue = haystack[mid];
  if (!pred(midValue)) {
    return searchImpl(haystack, needle, i, mid);
  } else {
    return searchImpl(haystack, needle, mid, j);
  }
}

function searchRangeImpl<T extends Numerical>(
    haystack: ArrayLike<T>, needle: T|CmpPred<T>, i: number, j: number): Range {
  const pred = makeCmpPred(needle);
  if (i === j) return [i, j];
  if (i + 1 === j) {
    if (pred(haystack[i]) <= 0) {
      return [i, j];
    } else {
      return [i, i];
    }
  }

  const mid = Math.floor((j - i) / 2) + i;
  const midValue = haystack[mid];
  const cmp = pred(midValue);

  if (cmp > 0) {
    return searchRangeImpl(haystack, needle, i, mid);
  } else if (cmp < 0) {
    return searchRangeImpl(haystack, needle, mid, j);
  } else {
    while (pred(haystack[i]) !== 0) i++;
    while (pred(haystack[j - 1]) !== 0) j--;
    return [i, j];
  }
}

// Given a sorted array of numerical values (|haystack|) and a value or
// predicate function |needle|, return the index of the last element in the
// array which is less than or equal to needle, or for which the predicate
// returns true. If all values of the array are greater than needle or the pred
// return false of all values, return -1.
export function search<T extends Numerical>(
    haystack: ArrayLike<T>, needle: T|BoolPred<T>): number {
  return searchImpl(haystack, needle, 0, haystack.length);
}

// Given a sorted array of numbers (|haystack|) and a |needle| return the
// half open range [i, j) of indexes where |haystack| is equal to needle or
// where the predicate === 0.
export function searchEq<T extends Numerical>(
    haystack: ArrayLike<T>, needle: T|CmpPred<T>, optRange?: Range): Range {
  const range = searchRange(haystack, needle, optRange);
  const [i, j] = range;
  const pred = makeCmpPred(needle);
  if (pred(haystack[i]) === 0) return range;
  return [j, j];
}

// Given a sorted array of numbers (|haystack|) and a |needle| return the
// smallest half open range [i, j) of indexes which contains |needle|.
export function searchRange<T extends Numerical>(
    haystack: ArrayLike<T>, needle: T|CmpPred<T>, optRange?: Range): Range {
  const [left, right] = optRange ? optRange : [0, haystack.length];
  return searchRangeImpl(haystack, needle, left, right);
}

// Given a sorted array of numbers (|haystack|) and a |needle| return a
// pair of indexes [i, j] such that:
// If there is at least one element in |haystack| smaller than |needle|
// i is the index of the largest such number otherwise -1;
// If there is at least one element in |haystack| larger than |needle|
// j is the index of the smallest such element otherwise -1.
//
// So we try to get the indexes of the two data points around needle
// or -1 if there is no such datapoint.
export function searchSegment<T extends Numerical>(
    haystack: ArrayLike<T>, needle: T|BoolPred<T>): Range {
  if (!haystack.length) return [-1, -1];

  const left = search(haystack, needle);
  if (left === -1) {
    return [left, 0];
  } else if (left + 1 === haystack.length) {
    return [left, -1];
  } else {
    return [left, left + 1];
  }
}
