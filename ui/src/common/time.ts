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

import {assertTrue} from '../base/logging';
import {asTPTimestamp, toTraceTime} from '../frontend/sql_types';

import {ColumnType} from './query_result';

// // Print a time to a string using no more than 3 digits.
// // Use this when readability is more desireable than precision.
// // Examples: 1234 -> 1.23ns
// //           123456789 -> 123ms
// //           123,123,123,123,123 -> 34h 12m
// //           1,000,000,023 -> 1 s
// //           1,230,000,023 -> 1.2 s
// function formatTimeReadable(time: TPTime) {
//   const sec = tpTimeToSeconds(time);
//   const units = ['s', 'ms', 'us', 'ns'];
//   const sign = Math.sign(sec);
//   let n = Math.abs(sec);
//   let u = 0;
//   while (n < 1 && n !== 0 && u < units.length - 1) {
//     n *= 1000;
//     u++;
//   }
//   return `${sign < 0 ? '-' : ''}${Math.round(n * 10) / 10} ${units[u]}`;
// }

// // 1000000023ns -> "1s 23ns"
// function formatTimeWithUnits(time: TPTime): string {
//   let result = '';
//   if (time < 1) return '0s';
//   const unitAndValue: [string, bigint][] = [
//     ['m', 60000000000n],
//     ['s', 1000000000n],
//     ['ms', 1000000n],
//     ['us', 1000n],
//     ['ns', 1n],
//   ];
//   unitAndValue.forEach(([unit, unitSize]) => {
//     if (time >= unitSize) {
//       const unitCount = time / unitSize;
//       result += unitCount.toLocaleString() + unit + ' ';
//       time %= unitSize;
//     }
//   });
//   return result.slice(0, -1);
// }

export function toNs(seconds: number) {
  return Math.round(seconds * 1e9);
}

export interface TimeFormatOpts {
  // TODO: Add auto option which takes the configured value from state
  domain?: 'absolute'|'trace';
  units?: boolean;
  digits?: number;
}

// Given an absolute time in TP units, print the time from the start of the
// trace as a string.
// Going forward this shall be the universal timestamp printing function
// superseding all others, with options to customise formatting and the domain.
// If minimal is true, the time will be printed without any units and in a
// minimal but still readable format, otherwise the time will be printed with
// units on each group of digits. Use minimal in places like tables and
// timelines where there are likely to be multiple timestamps in one place, and
// use the normal formatting in places that have one-off timestamps.
export function formatTimestamp(
    time: TPTime, opts: TimeFormatOpts = {}): string {
  const {domain = 'trace', units = false, digits = 9} = opts;
  const relTime = domain === 'trace' ? toTraceTime(asTPTimestamp(time)) : time;
  if (units) {
    return formatTime(relTime, digits);
  } else {
    return formatTime(relTime, digits);
  }
}

export function formatTimestampRaw(
    time: TPTime, opts: TimeFormatOpts = {}): [string, string|null] {
  const {domain = 'trace', units = false, digits = 9} = opts;
  const relTime = domain === 'trace' ? toTraceTime(asTPTimestamp(time)) : time;
  if (units) {
    return formatTimeRaw(relTime, digits);
  } else {
    return formatTimeRaw(relTime, digits);
  }
}

export interface DurationFormatOpts {
  mode?: 'full'|'short';
}

export function formatDurationRaw(
    duration: TPDuration,
    opts: DurationFormatOpts = {}): [string, string|null] {
  const {mode = 'short'} = opts;
  switch (mode) {
    case 'short':
      return formatTimeRaw(duration);
    case 'full':
      return formatTimeRaw(duration);
  }
}

// Converts a duration to a string
// In short mode, the precision is limited to only a handful of sig figs.
export function formatDuration(
    duration: TPDuration, opts: DurationFormatOpts = {}): string {
  const {mode = 'short'} = opts;
  switch (mode) {
    case 'short':
      return formatTime(duration);
    case 'full':
      return formatTime(duration);
  }
}

// export interface FormattedTime {
//   days: string;
//   hours: string;
//   minutes: string;
//   seconds: string;
//   millis: string;
//   micros: string;
//   nanos: string;
// }

export const SPACE = '\u2009';

export function formatTime(timestamp: TPTime, digits: number = 9): string {
  return formatTimeRaw(timestamp, digits).filter((x) => x !== null).join('.');
}

// Formats an absolute timestamp to a more human readable string
// 1ns -> 00:00:00.000 000 001
// 123,456,789ns -> 00:00:00.123 456 789
// 123,000,000,000ns -> 00:02:03.000 000 000
// 86,400,000,000,000ns -> 1d 00:00:00.000 000 000
// Always prints timestamps to the format: d+ hh:mm:ss.MMM UUU NNN
// Days are optional - only included when our timestamp is >= 1 day
// Days are always exactly 24 hours

// We want a way to specify how many decimal places we want to print
// E.g. 0 means all sub-seconds digits are elided
// 9 means all are shown
// 1-3 means millis are shown
// 4-6 means micros are shown
// 7-9 means nanos are shown
export function formatTimeRaw(
    timestamp: TPTime, digits: number = 9): [string, string|null] {
  const seconds = (timestamp / 1_000_000_000n) % 60n;
  const minutes = (timestamp / 60_000_000_000n) % 60n;
  const hours = (timestamp / 3_600_000_000_000n) % 24n;
  const days = (timestamp / 86_400_000_000_000n);

  const secondsStr = seconds.toString().padStart(2, '0');
  const minutesStr = minutes.toString().padStart(2, '0');
  const hoursStr = hours.toString().padStart(2, '0');

  const daysStr = days !== 0n ? `${days}d` : '';

  const hhmmssStr = `${hoursStr}:${minutesStr}:${secondsStr}`;
  const mmuunnStr = formatSubSeconds(timestamp, digits);

  // TODO: Optionally return these raw parts for rendering on two lines
  return [`${daysStr}${hhmmssStr}`, mmuunnStr];
}

function formatSubSeconds(timestamp: TPTime, digits: number): string|null {
  const nanos = timestamp % 1_000n;
  const micros = (timestamp / 1_000n) % 1_000n;
  const millis = (timestamp / 1_000_000n) % 1_000n;

  const nanosStr = nanos.toString().padStart(3, '0');
  const microsStr = micros.toString().padStart(3, '0');
  const millisStr = millis.toString().padStart(3, '0');

  if (digits <= 0) {
    return null;
  } else if (digits <= 3) {
    return `${millisStr}`;
  } else if (digits <= 6) {
    return `${millisStr}${SPACE}${microsStr}`;
  } else {
    return `${millisStr}${SPACE}${microsStr}${SPACE}${nanosStr}`;
  }
}

export function currentDateHourAndMinute(): string {
  const date = new Date();
  return `${date.toISOString().substr(0, 10)}-${date.getHours()}-${
      date.getMinutes()}`;
}

// Aliased "Trace Processor" time and duration types.
// Note(stevegolton): While it might be nice to type brand these in the future,
// for now we're going to keep things simple. We do a lot of maths with these
// timestamps and type branding requires a lot of jumping through hoops to
// coerse the type back to the correct format.
export type TPTime = bigint;
export type TPDuration = bigint;

export function tpTimeFromNanos(nanos: number): TPTime {
  return BigInt(Math.floor(nanos));
}

export function tpTimeFromSeconds(seconds: number): TPTime {
  return BigInt(Math.floor(seconds * 1e9));
}

export function tpTimeToNanos(time: TPTime): number {
  return Number(time);
}

export function tpTimeToMillis(time: TPTime): number {
  return Number(time) / 1e6;
}

export function tpTimeToSeconds(time: TPTime): number {
  return Number(time) / 1e9;
}

// Create a TPTime from an arbitrary SQL value.
// Throws if the value cannot be reasonably converted to a bigint.
// Assumes value is in nanoseconds.
export function tpTimeFromSql(value: ColumnType): TPTime {
  if (typeof value === 'bigint') {
    return value;
  } else if (typeof value === 'number') {
    return tpTimeFromNanos(value);
  } else if (value === null) {
    return 0n;
  } else {
    throw Error(`Refusing to create Timestamp from unrelated type ${value}`);
  }
}

export function tpDurationToSeconds(dur: TPDuration): number {
  return tpTimeToSeconds(dur);
}

export function tpDurationToNanos(dur: TPDuration): number {
  return tpTimeToSeconds(dur);
}

export function tpDurationFromNanos(nanos: number): TPDuration {
  return tpTimeFromNanos(nanos);
}

export function tpDurationFromSql(nanos: ColumnType): TPDuration {
  return tpTimeFromSql(nanos);
}

export interface Span<Unit, Duration = Unit> {
  get start(): Unit;
  get end(): Unit;
  get duration(): Duration;
  get midpoint(): Unit;
  contains(span: Unit|Span<Unit, Duration>): boolean;
  intersects(x: Span<Unit>): boolean;
  equals(span: Span<Unit, Duration>): boolean;
  add(offset: Duration): Span<Unit, Duration>;
  pad(padding: Duration): Span<Unit, Duration>;
}

export class TPTimeSpan implements Span<TPTime, TPDuration> {
  readonly start: TPTime;
  readonly end: TPTime;

  constructor(start: TPTime, end: TPTime) {
    assertTrue(
        start <= end,
        `Span start [${start}] cannot be greater than end [${end}]`);
    this.start = start;
    this.end = end;
  }

  get duration(): TPDuration {
    return this.end - this.start;
  }

  get midpoint(): TPTime {
    return (this.start + this.end) / 2n;
  }

  contains(x: TPTime|Span<TPTime, TPDuration>): boolean {
    if (typeof x === 'bigint') {
      return this.start <= x && x < this.end;
    } else {
      return this.start <= x.start && x.end <= this.end;
    }
  }

  intersects(x: Span<TPTime, TPDuration>): boolean {
    return !(x.end <= this.start || x.start >= this.end);
  }

  equals(span: Span<TPTime, TPDuration>): boolean {
    return this.start === span.start && this.end === span.end;
  }

  add(x: TPTime): Span<TPTime, TPDuration> {
    return new TPTimeSpan(this.start + x, this.end + x);
  }

  pad(padding: TPDuration): Span<TPTime, TPDuration> {
    return new TPTimeSpan(this.start - padding, this.end + padding);
  }
}
