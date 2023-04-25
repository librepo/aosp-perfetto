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
import {globals} from '../frontend/globals';

const EPSILON = 0.0000000001;

// TODO(hjd): Combine with timeToCode.
function timeToString(sec: number) {
  const units = ['s', 'ms', 'us', 'ns'];
  const sign = Math.sign(sec);
  let n = Math.abs(sec);
  let u = 0;
  while (n < 1 && n !== 0 && u < units.length - 1) {
    n *= 1000;
    u++;
  }
  return `${sign < 0 ? '-' : ''}${Math.round(n * 10) / 10} ${units[u]}`;
}

export function fromNs(ns: number) {
  return ns / 1e9;
}

export function toNsFloor(seconds: number) {
  return Math.floor(seconds * 1e9);
}

export function toNsCeil(seconds: number) {
  return Math.ceil(seconds * 1e9);
}

export function toNs(seconds: number) {
  return Math.round(seconds * 1e9);
}

// 1000000023ns -> "1.000 000 023"
function formatTimestamp(sec: number) {
  const parts = sec.toFixed(9).split('.');
  parts[1] = parts[1].replace(/\B(?=(\d{3})+(?!\d))/g, ' ');
  return parts.join('.');
}

// TODO(hjd): Rename to formatTimestampWithUnits
// 1000000023ns -> "1s 23ns"
export function timeToCode(value: number): string {
  let result = '';
  let ns = Math.round(value * 1e9);
  if (ns < 1) return '0s';
  const unitAndValue = [
    ['m', 60000000000],
    ['s', 1000000000],
    ['ms', 1000000],
    ['us', 1000],
    ['ns', 1],
  ];
  unitAndValue.forEach((pair) => {
    const unit = pair[0] as string;
    const val = pair[1] as number;
    if (ns >= val) {
      const i = Math.floor(ns / val);
      ns -= i * val;
      result += i.toLocaleString() + unit + ' ';
    }
  });
  return result.slice(0, -1);
}

export function currentDateHourAndMinute(): string {
  const date = new Date();
  return `${date.toISOString().substr(0, 10)}-${date.getHours()}-${
      date.getMinutes()}`;
}

// Type safe time type.
export type TimeType = number&{__type: 'Time'};

// Used for printing timestamps where
// - relative = print time from start of trace
// - absolute = print time from origin
type TimeOffset = 'relative'|'absolute';

// Helper class containing static functions for working with time
export abstract class Time {
  // Convert from a raw time value from trace processor
  static fromRaw(raw: number): TimeType {
    return raw / 1e9 as TimeType;
  }

  static fromNanos(nanos: number): TimeType {
    return nanos / 1e9 as TimeType;
  }

  static fromSeconds(seconds: number): TimeType {
    return seconds as TimeType;
  }

  // Convert to a raw time value in trace processor
  static toRaw(time: TimeType): number {
    return Math.floor(time * 1e9);
  }

  static toNanos(time: TimeType): number {
    return time * 1e9;
  }

  static toSeconds(time: TimeType): number {
    return time;
  }

  // Diff from a to b as a duration
  static delta(a: TimeType, b: TimeType): DurationType {
    return b - a as DurationType;
  }

  static add(a: TimeType, b: DurationType): TimeType {
    return a + b as TimeType;
  }

  static sub(a: TimeType, b: DurationType): TimeType {
    return a - b as TimeType;
  }

  static max(a: TimeType, b: TimeType): TimeType {
    return Math.max(a, b) as TimeType;
  }

  static min(a: TimeType, b: TimeType): TimeType {
    return Math.min(a, b) as TimeType;
  }

  // Round down to nearest quantization level
  static quantize(time: TimeType, stepSize: DurationType): TimeType {
    const quantized = stepSize * Math.floor(time / stepSize);
    return quantized as TimeType;
  }

  static midpoint(a: TimeType, b: TimeType): TimeType {
    return (a + b) / 2 as TimeType;
  }

  static applyTimeOffset(time: TimeType, offsetMode: TimeOffset = 'absolute'):
      TimeType {
    switch (offsetMode) {
      case 'absolute':
        return time;
      case 'relative':
        const traceOffset = Time.delta(globals.state.traceTime.start, time);
        return Time.add(Time.ZERO, traceOffset);
      default:
        const value: never = offsetMode;
        throw Error(`Value unhandled in switch statement ${value}`);
    }
  }

  static toCode(time: TimeType, offsetMode: TimeOffset = 'absolute'): string {
    const offsetTime = Time.applyTimeOffset(time, offsetMode);
    return timeToCode(Time.toSeconds(offsetTime));
  }

  static format(time: TimeType, offsetMode: TimeOffset = 'absolute'): string {
    const offsetTime = Time.applyTimeOffset(time, offsetMode);
    return formatTimestamp(Time.toSeconds(offsetTime));
  }

  static toString(time: TimeType, offsetMode: TimeOffset = 'absolute'): string {
    const offsetTime = Time.applyTimeOffset(time, offsetMode);
    return timeToString(Time.toSeconds(offsetTime));
  }

  // Maximum Time value in trace processor
  static get MAX(): TimeType {
    // Max time in trace processor is 2^63-1
    // This cannot be represented accurately using a number, but this problem
    // will go away when we use Bigint's for time
    return Time.fromRaw(9223372036854775807);
  }

  // Time cannot be negative
  static get MIN(): TimeType {
    return 0 as TimeType;
  }

  static get ZERO(): TimeType {
    return 0 as TimeType;
  }

  // -1 is used in a few parts of the UI to represent a null/unset state. While
  // these should be removed in favour of actual null/undefined values, this
  // type is here in the meantime.
  static get NULL(): TimeType {
    return -1 as TimeType;
  }
}

// Type safe duration type
export type DurationType = number&{__type: 'Duration'};

// Helper class containing static functions for working with durations
export abstract class Duration {
  // Convert from a raw time value from trace processor
  static fromRaw(raw: number): DurationType {
    return raw / 1e9 as DurationType;
  }

  static fromNanos(nanos: number): DurationType {
    return nanos / 1e9 as DurationType;
  }

  static fromSeconds(seconds: number): DurationType {
    return seconds as DurationType;
  }

  // Convert to a raw time value in trace processor
  static toRaw(dur: DurationType): number {
    return Math.floor(dur * 1e9);
  }

  static toNanos(dur: DurationType): number {
    return dur * 1e9;
  }

  static toSeconds(dur: DurationType): number {
    return dur;
  }

  static add(a: DurationType, b: DurationType): DurationType {
    return a + b as DurationType;
  }

  static sub(a: DurationType, b: DurationType): DurationType {
    return a - b as DurationType;
  }

  static divide(a: DurationType, b: number): DurationType {
    return a / b as DurationType;
  }

  static multiply(a: DurationType, b: number): DurationType {
    return a * b as DurationType;
  }

  static max(a: DurationType, b: DurationType): DurationType {
    return Math.max(a, b) as DurationType;
  }

  static min(a: DurationType, b: DurationType): DurationType {
    return Math.min(a, b) as DurationType;
  }

  // Calculates that largest integral power of 2 which is not greater than dur
  static bitFloor(dur: DurationType): DurationType {
    const raw = Duration.toRaw(dur);
    return Duration.fromRaw(Math.pow(2, Math.floor(Math.log2(raw))));
  }

  static toCode(dur: DurationType): string {
    return timeToCode(Duration.toSeconds(dur));
  }

  static format(dur: DurationType): string {
    return formatTimestamp(Duration.toSeconds(dur));
  }

  static toString(dur: DurationType): string {
    return timeToString(Duration.toSeconds(dur));
  }

  static get ZERO(): DurationType {
    return 0 as DurationType;
  }
}

export class TimeSpan {
  readonly start: TimeType;
  readonly end: TimeType;

  static fromSeconds(start: number, end: number): TimeSpan {
    return new TimeSpan(
        Time.fromSeconds(start),
        Time.fromSeconds(end),
    );
  }

  constructor(start: TimeType, end: TimeType) {
    assertTrue(start <= end);
    this.start = start;
    this.end = end;
  }

  clone() {
    return new TimeSpan(this.start, this.end);
  }

  equals(other: TimeSpan): boolean {
    return Math.abs(this.start - other.start) < EPSILON &&
        Math.abs(this.end - other.end) < EPSILON;
  }

  get duration() {
    return Time.delta(this.start, this.end);
  }

  isInBounds(sec: TimeType) {
    return this.start <= sec && sec <= this.end;
  }

  contains(other: TimeSpan) {
    return this.start <= other.start && other.end <= this.end;
  }
}
