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

import {PreciseTime} from '../base/precise_time';
import {Duration, Time} from '../base/time';
import {TimeInterval} from '../base/time_interval';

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
 * This implementation uses a PreciseTime for the start of the window, and
 * a number as the duration.
 */
export class PreciseTimeInterval {
  /**
   * Creates a new time window from two high precision time values.
   */
  static fromEndpoints(
    start: PreciseTime,
    end: PreciseTime,
  ): PreciseTimeInterval {
    return new PreciseTimeInterval(start, start.diff(end));
  }

  /**
   * Creates a new time window from two integer time values.
   */
  static fromIntegerEndpoints(start: Time, end: Time): PreciseTimeInterval {
    const duration = Duration.toNumber(Time.diff(start, end));
    return new PreciseTimeInterval(new PreciseTime(start), duration);
  }

  /**
   * Creates a new interval from a start time and a duration.
   */
  static after(start: PreciseTime, duration: number): PreciseTimeInterval {
    return new PreciseTimeInterval(start, duration);
  }

  /**
   * The start of the time window.
   */
  readonly start: PreciseTime;

  /**
   * The duration of the time window as a number.
   */
  readonly duration: number;

  /**
   * The end of the time window. Pre-calculated for efficiency.
   */
  readonly end: PreciseTime;

  /**
   * The interval describing the earliest and latest integer time value that
   * even partially overlaps this window.
   */
  get timeInterval(): TimeInterval {
    return TimeInterval.fromEndpoints(this.start.floor(), this.end.ceil());
  }

  private constructor(start: PreciseTime, duration: number) {
    this.start = start;
    this.duration = duration;
    this.end = start.addNumber(duration);
  }

  /**
   * Test whether this window is equivalent to another window.
   *
   * @param other The other window.
   * @param epsilon Epsilon used to compare floating point numbers.
   * @returns True if the windows are within an EPSILON of each other.
   */
  equals(other: PreciseTimeInterval, epsilon = 1e-6) {
    const startEq = this.start.isCloseTo(other.start, epsilon);
    const durEq = Math.abs(this.duration - other.duration) < epsilon;
    return startEq && durEq;
  }

  /**
   * Test whether this window contains a given instant in time.
   */
  contains(x: Time): boolean {
    return this.start.ceil() <= x && x < this.end.ceil();
  }

  /**
   * Test whether this window completely contains a time interval.
   */
  envelopes(start: Time, end: Time): boolean {
    return this.start.ceil() <= start && end <= this.end.ceil();
  }

  /**
   * Test whether this window overlaps an interval.
   */
  overlaps(start: Time, end: Time): boolean {
    return !(this.start.floor() >= end || this.end.ceil() <= start);
  }

  /**
   * Return a new window object which has the same duration but is panned over
   * by some amount left or right by some offset.
   *
   * @param offset The amount to move the window by.
   * @returns A new window object with the panning applied.
   */
  translate(x: number): PreciseTimeInterval {
    return new PreciseTimeInterval(this.start.addNumber(x), this.duration);
  }

  /**
   * Return a new window object whose duration is stretched or shrunk by a
   * ratio, centered on a given point.
   *
   * @param ratio The ratio to scale the duration by.
   * @param center The center point to align with.
   * @param minDur Clamp the minimum duration to this value.
   * @returns A new window object with the zoom applied.
   */
  scale(
    ratio: number,
    center: PreciseTime,
    minDur: number,
  ): PreciseTimeInterval {
    const newDuration = Math.max(minDur, this.duration * ratio);
    const offset = this.start.diff(center) / this.duration;

    const durationDelta = this.duration - newDuration;
    const start = this.start.addNumber(durationDelta * offset);

    return new PreciseTimeInterval(start, newDuration);
  }

  lerp(p: number): PreciseTime {
    return this.start.addNumber(p * this.duration);
  }

  unlerp(t: Time): number {
    return this.start.diffTime(t) / this.duration;
  }

  /**
   * Return a new window object with a certain amount of padding applied
   * symmetrically before and after the given window.
   *
   * @param x The amount of padding to apply before and after.
   * @returns A new window object with the padding applied.
   */
  expand(x: number): PreciseTimeInterval {
    return new PreciseTimeInterval(
      this.start.addNumber(-x),
      this.duration + 2 * x,
    );
  }

  /**
   * Return a new window where the duration is no less than a given value.
   * If the duration needs to be increased, the start and end times of the
   * window are adjusted equally.
   *
   * @param x The new window much be longer or equal to this duration.
   * @returns The clamped window.
   */
  ensureMinDuration(x: number): PreciseTimeInterval {
    if (this.duration >= x) {
      return this;
    }

    // Padding an equal amount on each side keeps the view centered
    const amountToPad = (x - this.duration) / 2;
    return this.expand(amountToPad);
  }

  /**
   * Return a new window with the same duration but centered on the midpoint
   * of the given span.
   *
   * @param start Start of the span to center on.
   * @param end End of the span to center on.
   * @returns A new window object.
   */
  centerOnSpan(start: Time, end: Time): PreciseTimeInterval {
    // Find the midpoint of the span
    const sum = start + end;
    const midpointBase = Time(sum / 2n);
    let midpoint;
    if (sum % 2n === 0n) {
      // Even
      midpoint = new PreciseTime(midpointBase);
    } else {
      // Odd
      midpoint = new PreciseTime(midpointBase, 0.5);
    }

    const newStart = midpoint.addNumber(-this.duration / 2);
    return new PreciseTimeInterval(newStart, this.duration);
  }

  /**
   * Return a new PreciseTimeInterval with the same duration but centered on a given
   * time.
   *
   * @param x The time to center on.
   * @returns A new window object centered on |t|.
   */
  centerOnTime(x: Time): PreciseTimeInterval {
    const newStart = new PreciseTime(x).addNumber(-this.duration / 2);
    return new PreciseTimeInterval(newStart, this.duration);
  }

  /**
   * Slide window to fit within a given time span, preserving duration.
   *
   * @param start Lower limit.
   * @param end Upper limit.
   * @returns A new window object.
   */
  fitWithin(start: Time, end: Time): PreciseTimeInterval {
    const maxDuration = Duration.toNumber(Time.diff(start, end));
    if (maxDuration < this.duration) {
      return new PreciseTimeInterval(new PreciseTime(start), maxDuration);
    }

    if (this.start.base < start) {
      return new PreciseTimeInterval(new PreciseTime(start), this.duration);
    } else if (this.end.base > end) {
      return new PreciseTimeInterval(
        new PreciseTime(end).addNumber(-this.duration),
        this.duration,
      );
    } else {
      return this;
    }
  }
}
