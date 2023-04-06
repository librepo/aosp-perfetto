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

import Long from 'long';
import {assertTrue} from '../base/logging';

// TODO(hjd): Combine with timeToCode.
export function timeToString(sec: number) {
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

export function quantize(timeNs: Long, intervalNs: number): Long {
  return timeNs.div(intervalNs).mul(intervalNs);
}

export function max(a: Long, b: Long): Long {
  return a.greaterThanOrEqual(b)? a : b;
}

// 1000000023ns -> "1.000 000 023"
export function formatTimestamp(sec: number) {
  const parts = sec.toFixed(9).split('.');
  parts[1] = parts[1].replace(/\B(?=(\d{3})+(?!\d))/g, ' ');
  return parts.join('.');
}

// TODO(hjd): Rename to formatTimestampWithUnits
// 1000000023ns -> "1s 23ns"
export function timeToCode(sec: number): string {
  let result = '';
  let ns = Math.round(sec * 1e9);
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

export class TimeSpan {
  readonly startRaw: Long;
  readonly start: number;
  readonly endRaw: Long;
  readonly end: number;

  constructor(start: number|Long, end: number|Long) {
    if (Long.isLong(start)) {
      this.startRaw = start;
      this.start = fromNs(start.toNumber());
    } else {
      this.startRaw = Long.fromNumber(toNs(start));
      this.start = start;
    }

    if (Long.isLong(end)) {
      this.endRaw = end;
      this.end = fromNs(end.toNumber());
    } else {
      this.endRaw = Long.fromNumber(toNs(end));
      this.end = end;
    }

    assertTrue(this.startRaw.lessThanOrEqual(this.endRaw));
  }

  clone() {
    return new TimeSpan(this.startRaw, this.endRaw);
  }

  equals(other: TimeSpan): boolean {
    return this.startRaw.eq(other.startRaw) && this.endRaw.eq(other.endRaw);
  }

  get duration(): number {
    return fromNs(this.endRaw.sub(this.startRaw).toNumber());
  }

  isInBounds(sec: number) {
    return this.start <= sec && sec <= this.end;
  }

  add(sec: number): TimeSpan {
    const add = Long.fromNumber(toNs(sec));
    return new TimeSpan(this.startRaw.add(add), this.endRaw.add(add));
  }

  contains(other: TimeSpan) {
    const a = this.startRaw.lessThanOrEqual(other.startRaw);
    const b = other.endRaw.lessThanOrEqual(this.endRaw);
    return a && b;
  }

  timeFromStart(timestamp: Long): Long {
    return timestamp.sub(this.startRaw);
  }
}
