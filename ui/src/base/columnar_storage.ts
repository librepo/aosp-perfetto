// Copyright (C) 2024 The Android Open Source Project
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

import {assertTrue} from "./logging";

/**
 * A utility class to store large data sets in a columnar-oriented fashion.
 * It saves memory and reduces GC pressure.
 * The columns must be provided in a template passed in the constructor in their
 * desired column format (see example below). This is because a `number` can be
 * represented in a columnar format either as an (U)Int16Array or (U)Int32Array.
 * The user has the responsibility to chose the best format for its columns.
 *
 * Example usage:
 *  const cs = new ColumnarStorage({  // At row-level
 *  name: new Array<string>(),        // name: string
 *  age: new Int16Array(),            // age: number
 *  bugs: new BigInt64Array(),        // bugs: BigInt
 * });
 * cs.append({
 *   name: 'Jack',
 *   age:  33,
 *   bugs: 5_000_000_000n,
 * });
 * cs.nextRow().name === 'Jack'
 */

type ArrayTypes = {
  [key: string]: // eslint-disable-next-line @typescript-eslint/no-explicit-any
  | Array<any>
    | Int32Array
    | BigInt64Array
    | Uint32Array
    | BigUint64Array
    | Int16Array
    | Uint16Array;
};

export type RowType<T extends ArrayTypes> = {
  [K in keyof T]: T[K] extends Array<infer U>
    ? U
    : T[K] extends Int32Array | Uint32Array | Int16Array | Uint16Array
      ? number
      : T[K] extends BigInt64Array | BigUint64Array
        ? bigint
        : never;
};

export class ColumnarStorage<T extends ArrayTypes> {
  private columns: {[K in keyof T]: T[K]};
  private _readIndex = 0;
  private _capacity = 0;
  private _size = 0;

  constructor(template: T, initialCapacity: number = 0) {
    this.columns = {} as {[K in keyof T]: T[K]};

    for (const key in template) {
      if (Object.prototype.hasOwnProperty.call(template, key)) {
        const arrayType = template[key];
        this.columns[key] = this.resizeColumn(arrayType, initialCapacity);
      }
    }
  }

  get size(): number {
    return this._capacity;
  }

  get capacity(): number {
    return this._capacity;
  }

  reserve(newSize: number): void {
    for (const key in this.columns) {
      if (Object.prototype.hasOwnProperty.call(this.columns, key)) {
        this.columns[key] = this.resizeColumn(this.columns[key], newSize);
      }
    }
  }

  append(value: RowType<T>) {
    const curCapacity = this._capacity;
    if (this._size == curCapacity) {
      const nextCapacity = curCapacity == 0 ? 1024 : ~~(curCapacity * 1.5);
      this.reserve(nextCapacity);
      assertTrue(this._size < this._capacity);
    }
    const writeIndex = this._size++;
    for (const key in value) {
      if (key in this.columns) {
        this.columns[key][writeIndex] = value[key];
      }
    }
  }

  nextRow(): RowType<T> | undefined {
    if (this._readIndex >= this._size) {
      return undefined;
    }
    const idx = this._readIndex++;
    const row: Partial<RowType<T>> = {};
    for (const key in this.columns) {
      if (Object.prototype.hasOwnProperty.call(this.columns, key)) {
        row[key] = this.columns[key][idx];
      }
    }
    return row as RowType<T>;
  }

  rewindReadCursor() {
    this._readIndex = 0;
  }

  getColumn<K extends keyof T>(columnName: K): T[K] {
    return this.columns[columnName];
  }

  private resizeColumn<U>(array: U, capacity: number): U {
    this._capacity = capacity;
    if (array instanceof Int32Array) {
      const newArray = new Int32Array(capacity);
      if (array.length > 0) {
        newArray.set(array.subarray(0, Math.min(capacity, array.length)));
      }
      return newArray as U;
    } else if (array instanceof Uint32Array) {
      const newArray = new Uint32Array(capacity);
      if (array.length > 0) {
        newArray.set(array.subarray(0, Math.min(capacity, array.length)));
      }
      return newArray as U;
    } else if (array instanceof BigInt64Array) {
      const newArray = new BigInt64Array(capacity);
      if (array.length > 0) {
        newArray.set(array.subarray(0, Math.min(capacity, array.length)));
      }
      return newArray as U;
    } else if (array instanceof BigUint64Array) {
      const newArray = new BigUint64Array(capacity);
      if (array.length > 0) {
        newArray.set(array.subarray(0, Math.min(capacity, array.length)));
      }
      return newArray as U;
    } else if (array instanceof Int16Array) {
      const newArray = new Int16Array(capacity);
      if (array.length > 0) {
        newArray.set(array.subarray(0, Math.min(capacity, array.length)));
      }
      return newArray as U;
    } else if (array instanceof Uint16Array) {
      const newArray = new Uint16Array(capacity);
      if (array.length > 0) {
        newArray.set(array.subarray(0, Math.min(capacity, array.length)));
      }
      return newArray as U;
    } else if (Array.isArray(array)) {
      return array.slice(0, capacity) as U;
    } else {
      throw new Error('Unsupported array type');
    }
  }
}
