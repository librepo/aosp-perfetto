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

import {Time, Duration} from './time';

/**
 * Represents a half-open interval of time [a, b) which represents the time in
 * the range |a <= t < b|.
 *
 * This class is immutable, meaning each mutating operation returns a new
 * TimeInterval instance.
 */
export class TimeInterval {
  /**
   * The empty TimeInterval starting and ending at t=0.
   */
  static readonly EMPTY = new TimeInterval(Time.ZERO, Time.ZERO);

  /**
   * Create a TimeInterval from a start time and a duration to extend to.
   */
  static after(start: Time, duration: Duration): TimeInterval {
    return new TimeInterval(start, Time.add(start, duration));
  }

  /**
   * Creates a new TimeInterval object from its start and end times.
   */
  static fromEndpoints(start: Time, end: Time): TimeInterval {
    return new TimeInterval(start, end);
  }

  /**
   * The start time of the interval.
   */
  readonly start: Time;

  /**
   * The end time of the interval.
   */
  readonly end: Time;

  /**
   * Create a TimeInterval for a given start and end time.
   */
  private constructor(start: Time, end: Time) {
    this.start = start;
    this.end = end;
  }

  /**
   * The duration of the interval.
   */
  get duration(): Duration {
    return Time.diff(this.start, this.end);
  }

  /**
   * Test whether this interval is exactly equivalent to another.
   */
  equals(other: TimeInterval): boolean {
    return this.start === other.start && this.end === other.end;
  }

  /**
   * Test whether this interval contains a an instant in time.
   */
  contains(x: Time): boolean {
    return this.start <= x && x < this.end;
  }

  /**
   * Test whether another interval is a subset of this one. I.e. entirely
   * contained within this one.
   */
  envelopes(start: Time, end: Time): boolean {
    return this.start <= start && end <= this.end;
  }

  /**
   * Test whether this interval overlaps another.
   */
  overlaps(start: Time, end: Time): boolean {
    return !(end <= this.start || start >= this.end);
  }

  /**
   * Return a new interval with the same length but shifted through time by a
   * certain duration.
   */
  translate(x: Duration): TimeInterval {
    return new TimeInterval(Time.add(this.start, x), Time.add(this.end, x));
  }

  /**
   * Symmetrically move the start backwards and the end forwards through time by
   * a certain amount.
   */
  expand(x: Duration): TimeInterval {
    return new TimeInterval(Time.sub(this.start, x), Time.add(this.end, x));
  }
}
