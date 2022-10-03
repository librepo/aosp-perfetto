// Copyright (C) 2022 The Android Open Source Project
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

import { assertExists } from './logging';

export class Lazy<T> {
  protected promisedValue?: Promise<T>;
  value?: T;

  private constructor() {}

  ready(): boolean {
    return !this.promisedValue;
  }

  then<U>(fn: (arg: T) => U): Lazy<U> {
    if (this.ready()) {
      return Lazy.fromValue(fn(assertExists(this.value)));
    }
    return Lazy.fromPromise(assertExists(this.promisedValue).then(fn));
  }

  static fromValue<T>(value: T): Lazy<T> {
    const result = new Lazy<T>();
    result.value = value;
    return result;
  }

  static fromPromise<T>(promise: Promise<T>): Lazy<T> {
    const result = new Lazy<T>();
    result.promisedValue = promise;
    promise.then((value) => {
      result.value = value;
      result.promisedValue = undefined;
    });
    return result;
  }
}
