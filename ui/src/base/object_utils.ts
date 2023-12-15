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

import {assertExists} from './logging';
import {exists} from './utils';

export type PathKey = string|number;
export type Path = PathKey[];

// Given an object, return a ref to the element at a given path.
// A path is formed of zero or more path nodes, and the target node.
// ['foo', 'bar', 'baz']
//  ^-----------^   ^
//   Path Nodes     `- Target Node
// A path is defined using an array of path-like elements: I.e. [string|number].
// Returns undefined if the target element doesn't exist, but throws if any
// elements other of the path nodes do not exist.
// E.g.
// const obj = {
//   foo: {},
// }
// lookupPath(foo, ['foo', 'bar']) -> undefined
// lookupPath(foo, ['baz']) -> undefined
// lookupPath(foo, ['baz', 'quux']) -> TypeError
// Note: This is an appropriate use of `any`, as we are knowingly getting fast
// and loose with the type system in this function: it's basically JavaScript.
// Attempting to pretend it's anything else would result in superfluous type
// assertions which would have no benefit.
// eslint-disable-next-line @typescript-eslint/no-explicit-any
export function lookupPath<T>(value: any, path: Path): T {
  let x = value;
  for (const node of path) {
    x = x[node];
  }
  return x;
}

// Semantically works in a very similar way to |lookupPath|, but set's the
// target node's value instead of retrieving it.
// eslint-disable-next-line @typescript-eslint/no-explicit-any
export function setPath<T>(value: any, path: Path, newValue: T): void {
  const pathClone = [...path];
  let o = value;
  while (pathClone.length > 1) {
    const p = assertExists(pathClone.shift());
    o = o[p];
  }

  const p = pathClone.shift();
  if (!exists(p)) {
    throw TypeError('Path array is empty');
  }
  o[p] = newValue;
}

export function shallowEquals(a: unknown, b: unknown) {
  if (a === b) {
    return true;
  }
  if (a === undefined || b === undefined) {
    return false;
  }
  if (a === null || b === null) {
    return false;
  }
  const objA = a as {[_: string]: {}};
  const objB = b as {[_: string]: {}};
  for (const key of Object.keys(objA)) {
    if (objA[key] !== objB[key]) {
      return false;
    }
  }
  for (const key of Object.keys(objB)) {
    if (objA[key] !== objB[key]) {
      return false;
    }
  }
  return true;
}

export function isString(s: unknown): s is string {
  return typeof s === 'string' || s instanceof String;
}

// Given a string enum |enum|, check that |value| is a valid member of |enum|.
export function isEnumValue<T extends {}>(
    enm: T, value: unknown): value is T[keyof T] {
  return Object.values(enm).includes(value);
}
