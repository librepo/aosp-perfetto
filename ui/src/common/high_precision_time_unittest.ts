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

import {Time, time} from '../base/time';

import {
  HighPrecisionTime as HPTime, HighPrecisionTime, TimeWindow,
} from './high_precision_time';

// Quick 'n' dirty function to convert a string to a HPtime
// Used to make tests more readable
// E.g. '1.3' -> {base: 1, offset: 0.3}
// E.g. '-0.3' -> {base: -1, offset: 0.7}
function mkTime(time: string): HPTime {
  const array = time.split('.');
  if (array.length > 2) throw new Error(`Bad time format ${time}`);
  const [base, fractions] = array;
  const negative = time.startsWith('-');
  const numBase = BigInt(base);

  if (fractions) {
    const numFractions = Number(`0.${fractions}`);
    if (negative) {
      return new HPTime(numBase - 1n, 1.0 - numFractions);
    } else {
      return new HPTime(numBase, numFractions);
    }
  } else {
    return new HPTime(numBase);
  }
}

function t(n: bigint) {
  return Time.fromRaw(n);
}

describe('Time', () => {
  it('should create a new Time object with the given base and offset', () => {
    const time = new HPTime(136n, 0.3);
    expect(time.base).toBe(136n);
    expect(time.offset).toBeCloseTo(0.3);
  });

  it('should normalize when offset is >= 1', () => {
    let time = new HPTime(1n, 2.3);
    expect(time.base).toBe(3n);
    expect(time.offset).toBeCloseTo(0.3);

    time = new HPTime(1n, 1);
    expect(time.base).toBe(2n);
    expect(time.offset).toBeCloseTo(0);
  });

  it('should normalize when offset is < 0', () => {
    const time = new HPTime(1n, -0.4);
    expect(time.base).toBe(0n);
    expect(time.offset).toBeCloseTo(0.6);
  });

  it('should store timestamps without losing precision', () => {
    let time = HPTime.fromTime(123n as time);
    expect(time.toTime()).toBe(123n as time);

    time = HPTime.fromTime(1152921504606846976n as time);
    expect(time.toTime()).toBe(1152921504606846976n as time);
  });

  it('should store and manipulate timestamps without losing precision', () => {
    let time = HPTime.fromTime(123n as time);
    time = time.addTime(Time.fromRaw(456n));
    expect(time.toTime()).toBe(579n);

    time = HPTime.fromTime(2315700508990407843n as time);
    time = time.addTime(2315718101717517451n as time);
    expect(time.toTime()).toBe(4631418610707925294n);
  });

  it('should add time', () => {
    const time1 = mkTime('1.3');
    const time2 = mkTime('3.1');
    const result = time1.add(time2);
    expect(result.base).toEqual(4n);
    expect(result.offset).toBeCloseTo(0.4);
  });

  it('should subtract time', () => {
    const time1 = mkTime('3.1');
    const time2 = mkTime('1.3');
    const result = time1.sub(time2);
    expect(result.base).toEqual(1n);
    expect(result.offset).toBeCloseTo(0.8);
  });

  it('should perform gte comparisions', () => {
    const time = mkTime('1.2');
    expect(time.gte(mkTime('0.5'))).toBeTruthy();
    expect(time.gte(mkTime('1.1'))).toBeTruthy();
    expect(time.gte(mkTime('1.2'))).toBeTruthy();
    expect(time.gte(mkTime('1.5'))).toBeFalsy();
    expect(time.gte(mkTime('5.5'))).toBeFalsy();
  });

  it('should perform gt comparisions', () => {
    const time = mkTime('1.2');
    expect(time.gt(mkTime('0.5'))).toBeTruthy();
    expect(time.gt(mkTime('1.1'))).toBeTruthy();
    expect(time.gt(mkTime('1.2'))).toBeFalsy();
    expect(time.gt(mkTime('1.5'))).toBeFalsy();
    expect(time.gt(mkTime('5.5'))).toBeFalsy();
  });

  it('should perform lt comparisions', () => {
    const time = mkTime('1.2');
    expect(time.lt(mkTime('0.5'))).toBeFalsy();
    expect(time.lt(mkTime('1.1'))).toBeFalsy();
    expect(time.lt(mkTime('1.2'))).toBeFalsy();
    expect(time.lt(mkTime('1.5'))).toBeTruthy();
    expect(time.lt(mkTime('5.5'))).toBeTruthy();
  });

  it('should perform lte comparisions', () => {
    const time = mkTime('1.2');
    expect(time.lte(mkTime('0.5'))).toBeFalsy();
    expect(time.lte(mkTime('1.1'))).toBeFalsy();
    expect(time.lte(mkTime('1.2'))).toBeTruthy();
    expect(time.lte(mkTime('1.5'))).toBeTruthy();
    expect(time.lte(mkTime('5.5'))).toBeTruthy();
  });

  it('should detect equality', () => {
    const time = new HPTime(1n, 0.2);
    expect(time.eq(new HPTime(1n, 0.2))).toBeTruthy();
    expect(time.eq(new HPTime(0n, 1.2))).toBeTruthy();
    expect(time.eq(new HPTime(-100n, 101.2))).toBeTruthy();
    expect(time.eq(new HPTime(1n, 0.3))).toBeFalsy();
    expect(time.eq(new HPTime(2n, 0.2))).toBeFalsy();
  });

  it('should clamp a time to a range', () => {
    const time1 = mkTime('1.2');
    const time2 = mkTime('5.4');
    const time3 = mkTime('2.8');
    const lower = mkTime('2.3');
    const upper = mkTime('4.5');
    expect(time1.clamp(lower, upper)).toEqual(lower);
    expect(time2.clamp(lower, upper)).toEqual(upper);
    expect(time3.clamp(lower, upper)).toEqual(time3);
  });

  it('should convert to timestamps', () => {
    expect(new HPTime(1n, .2).toTime('round')).toBe(1n);
    expect(new HPTime(1n, .5).toTime('round')).toBe(2n);
    expect(new HPTime(1n, .2).toTime('floor')).toBe(1n);
    expect(new HPTime(1n, .5).toTime('floor')).toBe(1n);
    expect(new HPTime(1n, .2).toTime('ceil')).toBe(2n);
    expect(new HPTime(1n, .5).toTime('ceil')).toBe(2n);
  });

  it('should divide', () => {
    let result = mkTime('1').divide(2);
    expect(result.base).toBe(0n);
    expect(result.offset).toBeCloseTo(0.5);

    result = mkTime('1.6').divide(2);
    expect(result.base).toBe(0n);
    expect(result.offset).toBeCloseTo(0.8);

    result = mkTime('-0.5').divide(2);
    expect(result.base).toBe(-1n);
    expect(result.offset).toBeCloseTo(0.75);

    result = mkTime('123.1').divide(123);
    expect(result.base).toBe(1n);
    expect(result.offset).toBeCloseTo(0.000813, 6);
  });

  it('should multiply', () => {
    let result = mkTime('1').multiply(2);
    expect(result.base).toBe(2n);
    expect(result.offset).toBeCloseTo(0);

    result = mkTime('1').multiply(2.5);
    expect(result.base).toBe(2n);
    expect(result.offset).toBeCloseTo(0.5);

    result = mkTime('-0.5').multiply(2);
    expect(result.base).toBe(-1n);
    expect(result.offset).toBeCloseTo(0.0);

    result = mkTime('123.1').multiply(25.5);
    expect(result.base).toBe(3139n);
    expect(result.offset).toBeCloseTo(0.05);
  });

  it('should convert to string', () => {
    expect(mkTime('1.3').toString()).toBe('1.3');
    expect(mkTime('12983423847.332533').toString()).toBe('12983423847.332533');
    expect(new HPTime(234n).toString()).toBe('234');
  });

  it('should calculate absolute', () => {
    let result = mkTime('-0.7').abs();
    expect(result.base).toEqual(0n);
    expect(result.offset).toBeCloseTo(0.7);

    result = mkTime('-1.3').abs();
    expect(result.base).toEqual(1n);
    expect(result.offset).toBeCloseTo(0.3);

    result = mkTime('-100').abs();
    expect(result.base).toEqual(100n);
    expect(result.offset).toBeCloseTo(0);

    result = mkTime('34.5345').abs();
    expect(result.base).toEqual(34n);
    expect(result.offset).toBeCloseTo(0.5345);
  });
});

describe('TimeWindow', () => {
  test('creates a TimeWindow correctly', () => {
    const start = new HighPrecisionTime(0n, 0.5);
    const end = new HighPrecisionTime(10n, 0.5);
    const window = TimeWindow.fromHPTime(start, end);

    expect(window.start).toEqual(start);
    expect(window.end).toEqual(end);
    expect(window.duration).toBeCloseTo(10);
  });

  test('intersects with another time window', () => {
    const window1 = new TimeWindow(new HighPrecisionTime(0n), 10);

    expect(window1.intersects(t(5n), t(15n))).toBe(true);
    expect(window1.intersects(t(0n), t(5n))).toBe(true);
    expect(window1.intersects(t(20n), t(30n))).toBe(false);
  });

  test('clamps duration correctly', () => {
    const window = new TimeWindow(new HighPrecisionTime(0n), 5);
    const clamped = window.clampDuration(10);

    expect(clamped.duration).toBe(10);
  });

  test('pads duration symmetrically', () => {
    const window = new TimeWindow(new HighPrecisionTime(0n), 10);
    const padded = window.pad(5);

    expect(padded.duration).toBe(20);
    expect(padded.start.number).toBeLessThan(window.start.number);
    expect(padded.end.number).toBeGreaterThan(window.end.number);
  });

  test('pans window correctly', () => {
    const window = new TimeWindow(new HighPrecisionTime(0n), 10);
    const panAmount = new HighPrecisionTime(5n);
    const panned = window.pan(panAmount);

    expect(panned.start.eq(new HighPrecisionTime(5n))).toBe(true);
    expect(panned.end.eq(new HighPrecisionTime(15n))).toBe(true);
  });

  test('zooms window around center', () => {
    const start = new HighPrecisionTime(0n);
    const end = new HighPrecisionTime(20n);
    const window = TimeWindow.fromHPTime(start, end);
    const center = new HighPrecisionTime(10n);
    const zoomed = window.zoom(0.5, center, 1);

    expect(zoomed.duration).toBeCloseTo(10);
    expect(zoomed.start.lt(start)).toBe(false);
    expect(zoomed.end.gt(end)).toBe(false);
  });

  test('checks if time window contains a specific time', () => {
    const window = new TimeWindow(new HighPrecisionTime(0n), 10);

    expect(window.contains(t(5n))).toBe(true);
    expect(window.contains(t(15n))).toBe(false);
  });

  test('checks if two time windows are equal', () => {
    const window1 = new TimeWindow(new HighPrecisionTime(0n), 10);
    const window2 = new TimeWindow(new HighPrecisionTime(0n), 10);
    const window3 = new TimeWindow(new HighPrecisionTime(5n), 15);

    expect(window1.equal(window2)).toBe(true);
    expect(window1.equal(window3)).toBe(false);
  });

  test('centers time window on a given time span', () => {
    const window = new TimeWindow(new HighPrecisionTime(0n), 10);
    const centeredWindow = window.centerOnSpan(t(10n), t(30n));

    // Should be centered on 20 with 5 either side
    expect(centeredWindow.start.base).toBe(15n);
    expect(centeredWindow.start.offset).toBe(0);

    // Duration should be the same
    expect(centeredWindow.duration).toBe(10);
  });

  test('adjusts time window to fit within a larger window', () => {
    const window = new TimeWindow(new HighPrecisionTime(0n), 10);
    const adjustedWindow = window.fitWithin(t(10n), t(30n));

    // Should be centered on 20 with 5 either side
    expect(adjustedWindow.start.base).toBe(10n);
    expect(adjustedWindow.start.offset).toBe(0);

    // Duration should be the same
    expect(adjustedWindow.duration).toBe(10);
  });

  test('adjusts time window to fit within a smaller span', () => {
    const window = new TimeWindow(new HighPrecisionTime(0n), 10);
    const adjustedWindow = window.fitWithin(t(10n), t(11n));

    // Should be centered on 20 with 5 either side
    expect(adjustedWindow.start.base).toBe(10n);
    expect(adjustedWindow.start.offset).toBe(0);
    expect(adjustedWindow.duration).toBe(1);
  });
});
