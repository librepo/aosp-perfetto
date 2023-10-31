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

export type PathKey = string|number;
export type Path = PathKey[];

// This any should be an unknown instead. However, due to a quirk in TS, this
// must be an any in order to support interfaces being passed into lookupPath.
// This issue is discussed here:
// https://github.com/microsoft/TypeScript/issues/15300 and here:
// https://stackoverflow.com/questions/37006008/typescript-index-signature-is-missing-in-type
export type StateObject = {
  // eslint-disable-next-line @typescript-eslint/no-explicit-any
  [key: PathKey]: any
};

// Given an object, return a ref to the object or item at at a given path.
// A path is defined using an array of path-like elements: I.e. [string|number].
// Returns undefined if the path doesn't exist.
export function lookupPath<T>(value: StateObject, path: Path): T|undefined {
  let o = value;
  for (const p of path) {
    if (p in o) {
      o = o[p] as StateObject;
    } else {
      return undefined;
    }
  }
  return o as T;
}

// eslint-disable-next-line @typescript-eslint/no-explicit-any
export function shallowEquals(a: any, b: any) {
  if (a === b) {
    return true;
  }
  if (a === undefined || b === undefined) {
    return false;
  }
  for (const key of Object.keys(a)) {
    if (a[key] !== b[key]) {
      return false;
    }
  }
  for (const key of Object.keys(b)) {
    if (a[key] !== b[key]) {
      return false;
    }
  }
  return true;
}

export function isString(s: unknown): s is string {
  return typeof s === 'string' || s instanceof String;
}
