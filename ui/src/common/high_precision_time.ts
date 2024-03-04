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

import {Duration, Time, time} from '../base/time';

export type RoundMode = 'round'|'floor'|'ceil';
export type Timeish = HighPrecisionTime|time;

// Stores a time as a bigint and an offset which is capable of:
// - Storing and reproducing "Time"s without losing precision.
// - Storing time with sub-nanosecond precision.
// This class is immutable - each operation returns a new object.
export class HighPrecisionTime {
  // Time in nanoseconds == base + offset
  // offset is kept in the range 0 <= x < 1 to avoid losing precision
  readonly base: bigint;
  readonly offset: number;
  static readonly ZERO = new HighPrecisionTime(0n);

  constructor(base: bigint = 0n, offset: number = 0) {
    // Normalize offset to sit in the range 0.0 <= x < 1.0
    const offsetFloor = Math.floor(offset);
    this.base = base + BigInt(offsetFloor);
    this.offset = offset - offsetFloor;
  }

  static fromTime(t: time): HighPrecisionTime {
    return new HighPrecisionTime(t, 0);
  }

  static fromNumber(x: number) {
    return new HighPrecisionTime(0n, x);
  }

  static max(a: HighPrecisionTime, b: HighPrecisionTime): HighPrecisionTime {
    return a.gt(b) ? a : b;
  }

  static min(a: HighPrecisionTime, b: HighPrecisionTime): HighPrecisionTime {
    return a.lt(b) ? a : b;
  }

  toTime(roundMode: RoundMode = 'floor'): time {
    switch (roundMode) {
    case 'round':
      return Time.fromRaw(this.base + BigInt(Math.round(this.offset)));
    case 'floor':
      return Time.fromRaw(this.base);
    case 'ceil':
      return Time.fromRaw(this.base + BigInt(Math.ceil(this.offset)));
    default:
      const exhaustiveCheck: never = roundMode;
      throw new Error(`Unhandled roundMode case: ${exhaustiveCheck}`);
    }
  }

  get number(): number {
    // WARNING: Number(bigint) can be surprisingly slow.
    // WARNING: Precision may be lost here.
    return Number(this.base) + this.offset;
  }

  add(other: HighPrecisionTime): HighPrecisionTime {
    return new HighPrecisionTime(
      this.base + other.base, this.offset + other.offset);
  }

  addNumber(x: number): HighPrecisionTime {
    return new HighPrecisionTime(this.base, this.offset + x);
  }

  addTime(t: time): HighPrecisionTime {
    return new HighPrecisionTime(this.base + t, this.offset);
  }

  sub(other: HighPrecisionTime): HighPrecisionTime {
    return new HighPrecisionTime(
      this.base - other.base, this.offset - other.offset);
  }

  subTime(t: time): HighPrecisionTime {
    return new HighPrecisionTime(this.base - t, this.offset);
  }

  subNumber(x: number): HighPrecisionTime {
    return this.add(HighPrecisionTime.fromNumber(-x));
  }

  divide(divisor: number): HighPrecisionTime {
    return this.multiply(1 / divisor);
  }

  multiply(factor: number): HighPrecisionTime {
    const factorFloor = Math.floor(factor);
    const newBase = this.base * BigInt(factorFloor);
    const additionalBit = Number(this.base) * (factor - factorFloor);
    const newOffset = factor * this.offset + additionalBit;
    return new HighPrecisionTime(newBase, newOffset);
  }

  // Return true if other time is within some epsilon
  eq(other: Timeish, epsilon = 1e-6): boolean {
    const x = HighPrecisionTime.fromHPTimeOrTime(other);
    return Math.abs(this.sub(x).number) < epsilon;
  }

  private static fromHPTimeOrTime(x: HighPrecisionTime|
                                  time): HighPrecisionTime {
    if (x instanceof HighPrecisionTime) {
      return x;
    } else if (typeof x === 'bigint') {
      return HighPrecisionTime.fromTime(x);
    } else {
      const y: never = x;
      throw new Error(`Invalid type ${y}`);
    }
  }

  lt(other: Timeish): boolean {
    const x = HighPrecisionTime.fromHPTimeOrTime(other);
    if (this.base < x.base) {
      return true;
    } else if (this.base === x.base) {
      return this.offset < x.offset;
    } else {
      return false;
    }
  }

  lte(other: Timeish): boolean {
    if (this.eq(other)) {
      return true;
    } else {
      return this.lt(other);
    }
  }

  gt(other: Timeish): boolean {
    return !this.lte(other);
  }

  gte(other: Timeish): boolean {
    return !this.lt(other);
  }

  clamp(lower: Timeish, upper: Timeish): HighPrecisionTime {
    if (this.lt(lower)) {
      return HighPrecisionTime.fromHPTimeOrTime(lower);
    } else if (this.gt(upper)) {
      return HighPrecisionTime.fromHPTimeOrTime(upper);
    } else {
      return this;
    }
  }

  toString(): string {
    const offsetAsString = this.offset.toString();
    if (offsetAsString === '0') {
      return this.base.toString();
    } else {
      return `${this.base}${offsetAsString.substring(1)}`;
    }
  }

  abs(): HighPrecisionTime {
    if (this.base >= 0n) {
      return this;
    }
    const newBase = -this.base;
    const newOffset = -this.offset;
    return new HighPrecisionTime(newBase, newOffset);
  }
}

type HPTime = HighPrecisionTime;

/**
 * Defines a window of time in TP time units with sub-integer precision. It is
 * defined using three values:
 *  - Offset (bigint)
 *  - Precise offset (number)
 *  - Duration (number)
 *
 * We often need to define a time window which has high absolute precision but
 * also sub-integer part to define things like the viewport (visible window) of
 * the timeline. We need high precision (>53bits) of precision to store the
 * start of the time window, and to enable panning smoothly between integer time
 * points, we also need sub-integer positioning. However, the duration of the
 * time window only needs number precision because we usually just use this to
 * convert to pixels across a screen for which 53 bits is more than enough.
 *
 * It's also usually more useful to have the duration in number format as that's
 * how it's most frequently used.
 *
 * This implementation uses a HighPrecisionTime for the start of the window, and
 * a number as the duration.
 */
export class TimeWindow {
  readonly start: HighPrecisionTime;
  readonly duration: number;
  readonly end: HighPrecisionTime;

  static fromHPTime(start: HPTime, end: HPTime): TimeWindow {
    return new TimeWindow(start, end.sub(start).number);
  }

  static fromTime(start: time, end: time): TimeWindow {
    const duration = Duration.toNumber(Time.diff(start, end));
    const startHpTime = new HighPrecisionTime(start);
    return new TimeWindow(startHpTime, duration);
  }

  constructor(start: HighPrecisionTime, duration: number) {
    this.start = start;
    this.duration = duration;
    this.end = start.addNumber(duration);
  }

  /**
   * Test whether this window intersects a given time span.
   * @param start The start of the time span.
   * @param end The end of the time span.
   * @returns True if the window intersects the span, false otherwise.
   */
  intersects(start: time, end: time): boolean {
    return !(this.start.gte(end) || this.end.lte(start));
  }

  /**
   * Test whether this window contains a given time.
   * @param time The time to test.
   * @returns True if the window contains the time, false otherwise.
   */
  contains(time: time): boolean {
    return this.start.lte(time) && this.end.gt(time);
  }

  /**
   * Test whether this window is equivalent to another window.
   * @param other The other window.
   * @param epsilon Epsilon used to compare floating point numbers.
   * @returns True if the windows are within an EPSILON of each other.
   */
  equal(other: TimeWindow, epsilon = 1e-6) {
    const startEq = this.start.eq(other.start, epsilon);
    const durEq = Math.abs(this.duration - other.duration) < epsilon;
    return startEq && durEq;
  }

  /**
   * Return a new window where the duration is no less than a given value.
   * @param duration The new window much be longer or equal to this duration.
   * @returns The clamped window.
   */
  clampDuration(duration: number): TimeWindow {
    if (this.duration >= duration) {
      return this;
    }

    // Padding an equal amount on each side keeps the view centered
    const amountToPad = (duration - this.duration) / 2;
    return this.pad(amountToPad);
  }

  /**
   * Return a new window object with a certain amount of padding applied
   * symmetrically before and after the given window.
   * @param amount The amount of padding to apply before and after.
   * @returns A new window object with the padding applied.
   */
  pad(amount: number): TimeWindow {
    return new TimeWindow(
      this.start.subNumber(amount),
      this.duration + (2 * amount));
  }

  /**
   * Return a new window object which has the same duration but is panned over
   * by some amount left or right by some offeset.
   * @param offset The amount to move the window by.
   * @returns A new window object with the panning applied.
   */
  pan(offset: HighPrecisionTime): TimeWindow {
    return new TimeWindow(this.start.add(offset), this.duration);
  }

  /**
   * Return a new window object whose duration is stretched or shrunk by a
   * ratio, centered on a given point.
   * @param ratio The ratio to scale the duration by.
   * @param center The center point to align with.
   * @param minDur Clamp the minimum duration to this value.
   * @returns A new window object with the zoom applied.
   */
  zoom(ratio: number, center: HighPrecisionTime, minDur: number): TimeWindow {
    const newDuration = Math.max(minDur, this.duration * ratio);
    const offset = center.sub(this.start).number / this.duration;

    const durationDelta = this.duration - newDuration;
    const start = this.start.addNumber(durationDelta * offset);

    return new TimeWindow(start, newDuration);
  }

  /**
   * Return a new window with the same duration but centered on the midpoint
   * of the given span.
   * @param start Start of the span to center on.
   * @param end End of the span to center on.
   * @returns A new window object.
   */
  centerOnSpan(start: time, end: time): TimeWindow {
    const midpoint = new HighPrecisionTime(start + end).divide(2);
    const newStart = midpoint.subNumber(this.duration / 2);
    return new TimeWindow(newStart, this.duration);
  }

  /**
   * Return a new TimeWindow with the same duration but centered on a given
   * time.
   * @param t The time to center on.
   * @returns A new window object centered on |t|.
   */
  centerOn(t: time): TimeWindow {
    const newStart = new HighPrecisionTime(t).subNumber(this.duration / 2);
    return new TimeWindow(newStart, this.duration);
  }

  /**
   * Slide window to fit within a given time span, preserving duration.
   * @param start Lower limit.
   * @param end Upper limit.
   * @returns A new window object.
   */
  fitWithin(start: time, end: time): TimeWindow {
    const maxDuration = Duration.toNumber(Time.diff(start, end));
    if (maxDuration < this.duration) {
      return new TimeWindow(new HighPrecisionTime(start), maxDuration);
    }

    if (this.start.lt(start)) {
      return new TimeWindow(new HighPrecisionTime(start), this.duration);
    } else if (this.end.gt(end)) {
      return new TimeWindow(
        new HighPrecisionTime(end).subNumber(this.duration), this.duration);
    } else {
      return this;
    }
  }
}
