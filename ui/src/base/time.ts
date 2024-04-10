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

/**
 * Represents an integer time format with at least 64 bit precision in the same
 * domain as the timestamps in trace processor.
 *
 * This type is branded for semantic reasons.
 *
 * All time values with this type must be in the same units and domain as
 * trace processor timestamps. As soon as we convert domains - e.g. convert
 * into an offset from the start of the trace, we can no longer use this
 * time, and we should use |duration| instead.
 */
export type Time = bigint & {__domain: 'trace'; __unit: 'trace'};

// The |duration| type is used to represent the duration of time between two
// |time|s. The domain is irrelevant because a duration is relative.
export type Duration = bigint & {__unit: 'trace'};

// The conversion factor for converting between different time units.
const TIME_UNITS_PER_SEC = 1e9;
const TIME_UNITS_PER_MILLISEC = 1e6;
const TIME_UNITS_PER_MICROSEC = 1e3;
const TIME_UNITS_PER_NANOSEC = 1;

// Cast a bigint to a |time|.
//
// Use this function with caution. The function is effectively a no-op in JS,
// but using it tells TypeScript that "this value is a time value". It's up to
// the caller to ensure the value is in the correct units and time domain.
//
// If you're reaching for this function after doing some maths on a |time|
// value and it's decayed to a |bigint| consider using the static math methods
// in |Time| instead, as they will do the appropriate casting for you.
export function Time(v: bigint): Time {
  return v as Time;
}

export namespace Time {
  // Negative time is never found in a trace - so -1 is commonly used as a flag
  // to represent a value is undefined or unset, without having to use a
  // nullable or union type.
  export const INVALID = Time(-1n);

  // The min and max possible values, considering times cannot be negative.
  export const MIN = Time(0n);
  export const MAX = Time(BigintMath.INT64_MAX);

  export const ZERO = Time(0n);

  // Convert number to a time value.
  // Note: number -> BigInt conversion is relatively slow.
  export function fromNumber(num: number): Time {
    return Time(BigInt(Math.floor(num)));
  }

  export function fromNanos(nanos: number): Time {
    return Time.fromNumber(nanos * TIME_UNITS_PER_NANOSEC);
  }

  export function fromMicros(millis: number): Time {
    return Time.fromNumber(millis * TIME_UNITS_PER_MICROSEC);
  }

  export function fromMillis(micros: number): Time {
    return Time.fromNumber(micros * TIME_UNITS_PER_MILLISEC);
  }

  export function fromSeconds(seconds: number): Time {
    return Time.fromNumber(seconds * TIME_UNITS_PER_SEC);
  }

  // Convert time to a number value.
  // Note: BigInt -> number conversion is relatively slow.
  export function toNumber(t: Time): number {
    return Number(t);
  }

  export function toNanos(t: Time): number {
    return Time.toNumber(t) / TIME_UNITS_PER_NANOSEC;
  }

  export function toMicros(t: Time): number {
    return Time.toNumber(t) / TIME_UNITS_PER_MICROSEC;
  }

  export function toMillis(t: Time): number {
    return Time.toNumber(t) / TIME_UNITS_PER_MILLISEC;
  }

  export function toSeconds(t: Time): number {
    return Time.toNumber(t) / TIME_UNITS_PER_SEC;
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
    return Duration(b - a);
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
}

// Cast a bigint to a |duration|.
//
// Use this function with caution. The function is effectively a no-op in JS,
// but using it tells TypeScript that "this value is a duration value". It's
// up to the caller to ensure the value is in the correct units.
//
// If you're reaching for this function after doing some maths on a |duration|
// value and it's decayed to a |bigint| consider using the static math methods
// in |duration| instead, as they will do the appropriate casting for you.
export function Duration(v: bigint): Duration {
  return v as Duration;
}

export namespace Duration {
  // The min and max possible duration values - durations can be negative.
  export const MIN = fromRaw(BigintMath.INT64_MIN);
  export const MAX = fromRaw(BigintMath.INT64_MAX);
  export const ZERO = Duration(0n);

  export function fromRaw(b: bigint): Duration {
    return b as Duration;
  }

  // Convert number to a time value.
  // Note: number -> BigInt conversion is relatively slow.
  export function fromNumber(num: number): Duration {
    return Duration(BigInt(Math.floor(num)));
  }

  export function fromNanos(nanos: number): Duration {
    return Duration.fromNumber(nanos * TIME_UNITS_PER_NANOSEC);
  }

  export function fromMicros(millis: number): Duration {
    return Duration.fromNumber(millis * TIME_UNITS_PER_MICROSEC);
  }

  export function fromMillis(micros: number): Duration {
    return Duration.fromNumber(micros * TIME_UNITS_PER_MILLISEC);
  }

  export function fromSeconds(seconds: number): Duration {
    return Duration.fromNumber(seconds * TIME_UNITS_PER_SEC);
  }

  export function toNumber(d: Duration): number {
    return Number(d);
  }

  export function sub(a: Duration, b: Duration): Duration {
    return Duration(a - b);
  }

  export function negate(x: Duration): Duration {
    return Duration(-x);
  }

  export function add(a: Duration, b: Duration): Duration {
    return Duration(a + b);
  }

  export function min(a: Duration, b: Duration): Duration {
    return Duration(BigintMath.min(a, b));
  }

  export function max(a: Duration, b: Duration): Duration {
    return Duration(BigintMath.max(a, b));
  }

  // Convert time to seconds as a number.
  // Use this function with caution. It loses precision and is slow.
  export function toSeconds(d: Duration) {
    return Number(d) / TIME_UNITS_PER_SEC;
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

  constructor(x: bigint) {
    this.sign = x < 0 ? '-' : '';

    const absTime = BigintMath.abs(x);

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

// Print the date only for a given date in ISO format.
export function toISODateOnly(date: Date) {
  const year = date.getUTCFullYear();
  const month = String(date.getUTCMonth() + 1).padStart(2, '0');
  const day = String(date.getUTCDate()).padStart(2, '0');

  return `${year}-${month}-${day}`;
}
