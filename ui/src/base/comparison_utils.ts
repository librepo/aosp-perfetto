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

import {ColumnType} from '../common/query_result';

export type ComparisonFn<X> = (a: X, b: X) => number;

export type SortDirection = 'DESC'|'ASC';

export const NUMBER_COMPARE: ComparisonFn<number> = (x, y) => {
  return x - y;
};

export const STRING_COMPARE: ComparisonFn<string> = (x, y) => {
  return x.localeCompare(y);
};

// Having a comparison function of type S and a getter that returns value of
// type S from value of type T, values of type T can be compared.
export function comparingBy<T, S>(
    getter: (t: T) => S, comparison: ComparisonFn<S>): ComparisonFn<T> {
  return (x, y) => {
    return comparison(getter(x), getter(y));
  };
}

export function comparingByNumber<T>(getter: (t: T) => number):
    ComparisonFn<T> {
  return comparingBy(getter, NUMBER_COMPARE);
}

export function comparingByString<T>(getter: (t: T) => string):
    ComparisonFn<T> {
  return comparingBy(getter, STRING_COMPARE);
}

export function undefinedFirst<X>(cmp: ComparisonFn<X>):
    ComparisonFn<X|undefined> {
  return (x, y) => {
    if (x === undefined) {
      return (y === undefined) ? 0 : -1;
    } else if (y === undefined) {
      return 1;
    } else {
      return cmp(x, y);
    }
  };
}

export function withDirection<T>(
    comparison: ComparisonFn<T>,
    sortDirection?: SortDirection): ComparisonFn<T> {
  if (sortDirection !== 'DESC') {
    return comparison;
  }

  return (x, y) => {
    return comparison(y, x);
  };
}

function columnTypeKind(a: ColumnType): number {
  if (a === null) {
    return 0;
  }
  if (typeof a === 'number') {
    return 1;
  }
  if (typeof a === 'string') {
    return 2;
  }
  // a is Uint8Array
  return 3;
}

// A comparison function for SQL values.
export function compareSqlData(a: ColumnType, b: ColumnType): number {
  if (a === null && b === null) {
    return 0;
  }
  if (typeof a === 'number' && typeof b === 'number') {
    return a - b;
  }
  if (typeof a === 'string' && typeof b === 'string') {
    return a.localeCompare(b);
  }
  if (a instanceof Uint8Array && b instanceof Uint8Array) {
    // Do the lexicographical comparison
    for (let i = 0; i < a.length && i < b.length; i++) {
      if (a[i] < b[i]) {
        return -1;
      }
      if (a[i] > b[i]) {
        return 1;
      }
    }
    // No discrepancies found in the common prefix, compare lengths of arrays.
    return a.length - b.length;
  }

  // Values are of different kinds, compare the kinds
  return columnTypeKind(a) - columnTypeKind(b);
}
