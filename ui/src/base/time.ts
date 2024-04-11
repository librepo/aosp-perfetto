// Copyright (C) 2018 The Android Open Source Project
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

import {BigintMath} from './bigint_math';
import {assertTrue} from './logging';

/**
 * Represents time in the same format as trace processor.
 *
 * This type uses a form of type branding, which means we don't have to include
 * the unit and offset values in the type, we can just use raw bigints, but
 * Typescript considers this a distinctly different type to a bigint, and will
 * not implicitly cast from bigints.
 */
export type Time = bigint & {__unit: 'ns'; __offset: 'bootTime'};

/**
 * Duration type which uses the same unit as trace processor, but it's offset is left purposely undefined.
 * Time values can decay to a Duration but not vice versa.
 */
export type Duration = bigint & {__unit: 'ns'};

// The conversion factor for converting between different time units.
const TIME_UNITS_PER_SEC = 1e9;
const TIME_UNITS_PER_MILLISEC = 1e6;

/**
 * Assert that this bigint is a Time value.
 *
 * This function is effectively a no-op, but just tells typescript this value is
 * a Time value, without having to write a manual type assert which can lead to
 * errors.
 *
 * @param x The raw bigint.
 * @returns The same value as a Time value.
 */
export function Time(x: bigint): Time {
  return x as Time;
}

export namespace Time {
  // Convert seconds (number) to a time value.
  // Note: number -> BigInt conversion is relatively slow.
  export function fromSeconds(seconds: number): Time {
    return Time(BigInt(Math.floor(seconds * TIME_UNITS_PER_SEC)));
  }

  // Convert time value to seconds and return as a number (i.e. float).
  // Warning: This function is lossy, i.e. precision is lost when converting
  // BigInt -> number.
  // Note: BigInt -> number conversion is relatively slow.
  export function toSeconds(t: Time): number {
    return Number(t) / TIME_UNITS_PER_SEC;
  }

  // Convert milliseconds (number) to a time value.
  // Note: number -> BigInt conversion is relatively slow.
  export function fromMillis(millis: number): Time {
    return Time(BigInt(Math.floor(millis * TIME_UNITS_PER_MILLISEC)));
  }

  // Convert time value to milliseconds and return as a number (i.e. float).
  // Warning: This function is lossy, i.e. precision is lost when converting
  // BigInt -> number.
  // Note: BigInt -> number conversion is relatively slow.
  export function toMillis(t: Time): number {
    return Number(t) / TIME_UNITS_PER_MILLISEC;
  }

  // Convert a Date object to a time value, given an offset from the unix epoch.
  // Note: number -> BigInt conversion is relatively slow.
  export function fromDate(d: Date, offset: Duration): Time {
    const millis = d.getTime();
    const t = Time.fromMillis(millis);
    return Time.add(t, offset);
  }

  // Convert time value to a Date object, given an offset from the unix epoch.
  // Warning: This function is lossy, i.e. precision is lost when converting
  // BigInt -> number.
  // Note: BigInt -> number conversion is relatively slow.
  export function toDate(t: Time, offset: Duration): Date {
    const timeSinceEpoch = Time.sub(t, offset);
    const millis = Time.toMillis(timeSinceEpoch);
    return new Date(millis);
  }

  // Find the closest previous midnight for a given time value.
  export function getLatestMidnight(time: Time, offset: Duration): Time {
    const date = Time.toDate(time, offset);
    const floorDay = new Date(
      Date.UTC(date.getUTCFullYear(), date.getUTCMonth(), date.getUTCDate()),
    );

    return Time.fromDate(floorDay, offset);
  }

  export function add(t: Time, d: Duration): Time {
    return Time(t + d);
  }

  export function sub(t: Time, d: Duration): Time {
    return Time(t - d);
  }

  export function diff(a: Time, b: Time): Duration {
    return Duration(a - b);
  }

  export function min(a: Time, b: Time): Time {
    return Time(BigintMath.min(a, b));
  }

  export function max(a: Time, b: Time): Time {
    return Time(BigintMath.max(a, b));
  }

  export function quantFloor(a: Time, b: Duration): Time {
    return Time(BigintMath.quantFloor(a, b));
  }

  export function quantCeil(a: Time, b: Duration): Time {
    return Time(BigintMath.quantCeil(a, b));
  }

  export function quant(a: Time, b: Duration): Time {
    return Time(BigintMath.quant(a, b));
  }

  // Format time as seconds.
  export function formatSeconds(time: Time): string {
    return Time.toSeconds(time).toString() + ' s';
  }

  export function toTimecode(time: Time): Timecode {
    return new Timecode(time);
  }

  // Negative time is never found in a trace - so -1 is commonly used as a flag
  // to represent a value is undefined or unset, without having to use a
  // nullable or union type.
  export const INVALID = Time(-1n);

  // The min and max possible values, considering times cannot be negative.
  export const MIN = Time(0n);
  export const MAX = Time(BigintMath.INT64_MAX);

  export const ZERO = Time(0n);
}

/**
 * Assert that this bigint is a Duration value.
 *
 * This function is effectively a no-op, but just tells typescript this value is
 * a Duration value, without having to write a manual type assert which can lead
 * to errors.
 *
 * @param x The raw bigint.
 * @returns The same value as a Duration value.
 */
export function Duration(x: bigint): Duration {
  return x as Duration;
}

export namespace Duration {
  export function min(a: Duration, b: Duration): Duration {
    return Duration(BigintMath.min(a, b));
  }

  export function max(a: Duration, b: Duration): Duration {
    return Duration(BigintMath.max(a, b));
  }

  export function fromMillis(millis: number) {
    return BigInt(Math.floor((millis / 1e3) * TIME_UNITS_PER_SEC));
  }

  // Convert time to seconds as a number.
  // Use this function with caution. It loses precision and is slow.
  export function toSeconds(d: Duration) {
    return Number(d) / TIME_UNITS_PER_SEC;
  }

  export function add(a: Duration, b: Duration): Duration {
    return Duration(a + b);
  }

  export function sub(a: Duration, b: Duration): Duration {
    return Duration(a - b);
  }

  // Print duration as as human readable string - i.e. to only a handful of
  // significant figues.
  // Use this when readability is more desireable than precision.
  // Examples: 1234 -> 1.23ns
  //           123456789 -> 123ms
  //           123,123,123,123,123 -> 34h 12m
  //           1,000,000,023 -> 1 s
  //           1,230,000,023 -> 1.2 s
  export function humanise(dur: Duration): string {
    const sec = Duration.toSeconds(dur);
    const units = ['s', 'ms', 'us', 'ns'];
    const sign = Math.sign(sec);
    let n = Math.abs(sec);
    let u = 0;
    while (n < 1 && n !== 0 && u < units.length - 1) {
      n *= 1000;
      u++;
    }
    return `${sign < 0 ? '-' : ''}${Math.round(n * 10) / 10}${units[u]}`;
  }

  // Print duration with absolute precision.
  export function format(duration: Duration): string {
    let result = '';
    if (duration < 1) return '0s';
    const unitAndValue: [string, bigint][] = [
      ['h', 3_600_000_000_000n],
      ['m', 60_000_000_000n],
      ['s', 1_000_000_000n],
      ['ms', 1_000_000n],
      ['us', 1_000n],
      ['ns', 1n],
    ];
    unitAndValue.forEach(([unit, unitSize]) => {
      if (duration >= unitSize) {
        const unitCount = duration / unitSize;
        result += unitCount.toLocaleString() + unit + ' ';
        duration = Duration(duration % unitSize);
      }
    });
    return result.slice(0, -1);
  }

  export function formatSeconds(dur: Duration): string {
    return Duration.toSeconds(dur).toString() + ' s';
  }

  // The min and max possible duration values - durations can be negative.
  export const MIN = Duration(BigintMath.INT64_MIN);
  export const MAX = Duration(BigintMath.INT64_MAX);
  export const ZERO = Duration(0n);
}

// This class takes a time and converts it to a set of strings representing a
// time code where each string represents a group of time units formatted with
// an appropriate number of leading zeros.
export class Timecode {
  public readonly sign: string;
  public readonly days: string;
  public readonly hours: string;
  public readonly minutes: string;
  public readonly seconds: string;
  public readonly millis: string;
  public readonly micros: string;
  public readonly nanos: string;

  constructor(time: Time) {
    this.sign = time < 0 ? '-' : '';

    const absTime = BigintMath.abs(time);

    const days = absTime / 86_400_000_000_000n;
    const hours = (absTime / 3_600_000_000_000n) % 24n;
    const minutes = (absTime / 60_000_000_000n) % 60n;
    const seconds = (absTime / 1_000_000_000n) % 60n;
    const millis = (absTime / 1_000_000n) % 1_000n;
    const micros = (absTime / 1_000n) % 1_000n;
    const nanos = absTime % 1_000n;

    this.days = days.toString();
    this.hours = hours.toString().padStart(2, '0');
    this.minutes = minutes.toString().padStart(2, '0');
    this.seconds = seconds.toString().padStart(2, '0');
    this.millis = millis.toString().padStart(3, '0');
    this.micros = micros.toString().padStart(3, '0');
    this.nanos = nanos.toString().padStart(3, '0');
  }

  // Get the upper part of the timecode formatted as: [-]DdHH:MM:SS.
  get dhhmmss(): string {
    const days = this.days === '0' ? '' : `${this.days}d`;
    return `${this.sign}${days}${this.hours}:${this.minutes}:${this.seconds}`;
  }

  // Get the subsecond part of the timecode formatted as: mmm uuu nnn.
  // The "space" char is configurable but defaults to a normal space.
  subsec(spaceChar: string = ' '): string {
    return `${this.millis}${spaceChar}${this.micros}${spaceChar}${this.nanos}`;
  }

  // Formats the entire timecode to a string.
  toString(spaceChar: string = ' '): string {
    return `${this.dhhmmss}.${this.subsec(spaceChar)}`;
  }
}

export function currentDateHourAndMinute(): string {
  const date = new Date();
  return `${date
    .toISOString()
    .substr(0, 10)}-${date.getHours()}-${date.getMinutes()}`;
}

// Create a Time value from an arbitrary SQL value.

// Represents a half-open interval of time in the form [start, end).
// E.g. interval contains all time values which are >= start and < end.
export interface Span<TimeT, DurationT = TimeT> {
  get start(): TimeT;
  get end(): TimeT;
  get duration(): DurationT;
  get midpoint(): TimeT;
  contains(span: TimeT | Span<TimeT, DurationT>): boolean;
  intersectsInterval(span: Span<TimeT, DurationT>): boolean;
  intersects(a: TimeT, b: TimeT): boolean;
  equals(span: Span<TimeT, DurationT>): boolean;
  add(offset: DurationT): Span<TimeT, DurationT>;
  sub(offset: DurationT): Span<TimeT, DurationT>;
  pad(padding: DurationT): Span<TimeT, DurationT>;
}

export class TimeSpan implements Span<Time, Duration> {
  static readonly ZERO = new TimeSpan(Time.ZERO, Time.ZERO);
  readonly start: Time;
  readonly end: Time;

  constructor(start: Time, end: Time) {
    assertTrue(
      start <= end,
      `Span start [${start}] cannot be greater than end [${end}]`,
    );
    this.start = start;
    this.end = end;
  }

  static fromTimeAndDuration(start: Time, duration: Duration): TimeSpan {
    return new TimeSpan(start, Time.add(start, duration));
  }

  get duration(): Duration {
    return Duration(this.end - this.start);
  }

  get midpoint(): Time {
    return Time((this.start + this.end) / 2n);
  }

  contains(x: Time | Span<Time, Duration>): boolean {
    if (typeof x === 'bigint') {
      return this.start <= x && x < this.end;
    } else {
      return this.start <= x.start && x.end <= this.end;
    }
  }

  intersectsInterval(span: Span<Time, Duration>): boolean {
    return !(span.end <= this.start || span.start >= this.end);
  }

  intersects(start: Time, end: Time): boolean {
    return !(end <= this.start || start >= this.end);
  }

  equals(span: Span<Time, Duration>): boolean {
    return this.start === span.start && this.end === span.end;
  }

  add(x: Duration): Span<Time, Duration> {
    return new TimeSpan(Time.add(this.start, x), Time.add(this.end, x));
  }

  sub(x: Duration): Span<Time, Duration> {
    return new TimeSpan(Time.sub(this.start, x), Time.sub(this.end, x));
  }

  pad(padding: Duration): Span<Time, Duration> {
    return new TimeSpan(
      Time.sub(this.start, padding),
      Time.add(this.end, padding),
    );
  }
}

// Print the date only for a given date in ISO format.
export function toISODateOnly(date: Date) {
  const year = date.getUTCFullYear();
  const month = String(date.getUTCMonth() + 1).padStart(2, '0');
  const day = String(date.getUTCDate()).padStart(2, '0');

  return `${year}-${month}-${day}`;
}
