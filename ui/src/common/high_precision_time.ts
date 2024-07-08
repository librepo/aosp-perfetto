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

import {Time, time} from '../base/time';

export type RoundMode = 'round' | 'floor' | 'ceil';

/**
 * Represents a time value in trace processor units, which is capable of
 * representing a time with at least 64 bit integer precision but also 53 bits
 * of fractional precision.
 *
 * This class is immutable - any methods that modify this time will return a new
 * copy containing instead.
 */
export class HighPrecisionTime {
  // time value == |integralPart| + |fractionalPart|
  // |fractionalPart| is kept in the range 0 <= x < 1 to avoid losing precision
  readonly integralPart: bigint;
  readonly fractionalPart: number;

  static get ZERO(): HighPrecisionTime {
    return new HighPrecisionTime(0n);
  }

  constructor(integralPart: bigint = 0n, fractionalPart: number = 0) {
    // Normalize fractionalPart to sit in the range 0.0 <= x < 1.0
    const offsetFloor = Math.floor(fractionalPart);
    this.integralPart = integralPart + BigInt(offsetFloor);
    this.fractionalPart = fractionalPart - offsetFloor;
  }

  static fromTime(t: time): HighPrecisionTime {
    return new HighPrecisionTime(t, 0);
  }

  toTime(roundMode: RoundMode = 'floor'): time {
    switch (roundMode) {
      case 'round':
        return Time.fromRaw(
          this.integralPart + BigInt(Math.round(this.fractionalPart)),
        );
      case 'floor':
        return Time.fromRaw(this.integralPart);
      case 'ceil':
        return Time.fromRaw(
          this.integralPart + BigInt(Math.ceil(this.fractionalPart)),
        );
      default:
        const exhaustiveCheck: never = roundMode;
        throw new Error(`Unhandled roundMode case: ${exhaustiveCheck}`);
    }
  }

  toNumber(): number {
    return Number(this.integralPart) + this.fractionalPart;
  }

  add(other: HighPrecisionTime): HighPrecisionTime {
    return new HighPrecisionTime(
      this.integralPart + other.integralPart,
      this.fractionalPart + other.fractionalPart,
    );
  }

  addTime(ts: time): HighPrecisionTime {
    return new HighPrecisionTime(this.integralPart + ts, this.fractionalPart);
  }

  addNumber(n: number): HighPrecisionTime {
    return new HighPrecisionTime(this.integralPart, this.fractionalPart + n);
  }

  sub(other: HighPrecisionTime): HighPrecisionTime {
    return new HighPrecisionTime(
      this.integralPart - other.integralPart,
      this.fractionalPart - other.fractionalPart,
    );
  }

  subTime(ts: time): HighPrecisionTime {
    return new HighPrecisionTime(this.integralPart - ts, this.fractionalPart);
  }

  subNumber(n: number): HighPrecisionTime {
    return new HighPrecisionTime(this.integralPart, this.fractionalPart - n);
  }

  equals(other: HighPrecisionTime, epsilon: number = 1e-6): boolean {
    return Math.abs(this.sub(other).toNumber()) < epsilon;
  }

  containedWithin(start: time, end: time): boolean {
    return this.integralPart >= start && this.integralPart < end;
  }

  lt(t: time): boolean {
    return this.integralPart < t;
  }

  lte(t: time): boolean {
    return (
      this.integralPart < t ||
      (this.integralPart === t &&
        Math.abs(this.fractionalPart - 0.0) < Number.EPSILON)
    );
  }

  gt(t: time): boolean {
    return (
      this.integralPart > t ||
      (this.integralPart === t &&
        Math.abs(this.fractionalPart - 0.0) > Number.EPSILON)
    );
  }

  gte(t: time): boolean {
    return this.integralPart >= t;
  }

  clamp(lower: time, upper: time): HighPrecisionTime {
    if (this.integralPart < lower) {
      return new HighPrecisionTime(lower);
    } else if (this.integralPart >= upper) {
      return new HighPrecisionTime(upper);
    } else {
      return this;
    }
  }

  abs(): HighPrecisionTime {
    if (this.integralPart >= 0n) {
      return this;
    }
    const newBase = -this.integralPart;
    const newOffset = -this.fractionalPart;
    return new HighPrecisionTime(newBase, newOffset);
  }

  toString(): string {
    const offsetAsString = this.fractionalPart.toString();
    if (offsetAsString === '0') {
      return this.integralPart.toString();
    } else {
      return `${this.integralPart}${offsetAsString.substring(1)}`;
    }
  }
}
