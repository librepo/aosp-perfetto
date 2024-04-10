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

import {Duration, Time} from './time';

/**
 * Represents a time value with the same precision as |time| but with fractional
 * resolution.
 *
 * The main use case is for storing the start time of the visible window, to
 * allow sub-nanosecond scrolling when zoomed in.
 *
 * Key features:
 * - At least 64 bits of integer precision.
 * - At least 32 bits of sub-integer (fractional) precision.
 * - Immutable - each operation returns a new object.
 *
 * Note; An equally valid way to represent these values would be using a bigint
 * with a different resolution, i.e. left shifted by 32 bits. Bigints can have
 * arbitrary precision so this is perfectly valid.
 */
export class PreciseTime {
  /**
   * Quick 'n' dirty function to create a PreciseTime from a string.
   * E.g. '1.3' -> {base: 1, offset: 0.3}
   * E.g. '-0.3' -> {base: -1, offset: 0.7}
   */
  static parse(s: string): PreciseTime {
    const array = s.split('.');
    if (array.length > 2) throw new Error(`Invalid time format: '${s}'`);
    const [integer, fractional] = array;
    const negative = s.startsWith('-');
    const numBase = BigInt(integer);

    if (fractional) {
      const numFractions = Number(`0.${fractional}`);
      if (negative) {
        const base = Time(numBase - 1n);
        return new PreciseTime(base, 1.0 - numFractions);
      } else {
        return new PreciseTime(Time(numBase), numFractions);
      }
    } else {
      return new PreciseTime(Time(numBase));
    }
  }

  /**
   * Integer part.
   */
  readonly base: Time;

  /**
   * Fractional part, normalized within the range 0 <= x < 1.
   */
  readonly fractional: number;

  /**
   * Creates a new |PreciseTime| instance from a bigint and a number.
   *
   * The resulting object represents the time value |base + offset|.
   *
   * @param base - The base time value (`bigint`).
   * @param offset - [Optional] The fractional offset (defaults to 0).
   */
  constructor(base: Time, offset: number = 0) {
    // Normalize offset within the range 0 <= x < 1 to avoid losing precision
    const offsetFloor = Math.floor(offset);
    this.base = Time.add(base, Duration.fromNumber(offsetFloor));
    this.fractional = offset - offsetFloor;
  }

  /**
   * Round to the nearest integer.
   */
  round(): Time {
    return Time(this.base + BigInt(Math.round(this.fractional)));
  }

  /**
   * Round up to the nearest integer.
   */
  ceil(): Time {
    return Time(this.base + BigInt(Math.ceil(this.fractional)));
  }

  /**
   * Round down to the nearest integer.
   */
  floor(): Time {
    return this.base;
  }

  /**
   * Returns a new PreciseTime with a duration added to it.
   *
   * @param duration The value to add.
   */
  addNumber(duration: number): PreciseTime {
    return new PreciseTime(this.base, this.fractional + duration);
  }

  /**
   * Returns the difference between this time and another.
   *
   * Equivalent to |other - this|.
   */
  diff(other: PreciseTime): number {
    const base = Time.diff(this.base, other.base);
    const offset = other.fractional - this.fractional;
    return Number(base) + offset;
  }

  /**
   * Returns the difference between this time and an integer time value.
   *
   * Equivalent to |t - this|.
   */
  diffTime(t: Time): number {
    return Number(Time.diff(this.base, t)) - this.fractional;
  }

  /**
   * Test whether |other| is close to this time.
   */
  isCloseTo(other: PreciseTime, epsilon = 1e-6): boolean {
    return Math.abs(this.diff(other)) < epsilon;
  }

  /**
   * Print this time instance as a string using a natural representation.
   */
  toString(): string {
    const offsetAsString = this.fractional.toString();
    if (offsetAsString === '0') {
      return this.floor().toString();
    } else {
      return `${this.floor()}${offsetAsString.substring(1)}`;
    }
  }
}
