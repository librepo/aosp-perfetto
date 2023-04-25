// Copyright (C) 2019 The Android Open Source Project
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

import {
  Duration,
  DurationType,
  Time,
  TimeSpan,
  timeToCode,
  TimeType,
} from './time';

test('seconds to code', () => {
  expect(timeToCode(3)).toEqual('3s');
  expect(timeToCode(60)).toEqual('1m');
  expect(timeToCode(63)).toEqual('1m 3s');
  expect(timeToCode(63.2)).toEqual('1m 3s 200ms');
  expect(timeToCode(63.2221)).toEqual('1m 3s 222ms 100us');
  expect(timeToCode(63.2221111)).toEqual('1m 3s 222ms 111us 100ns');
  expect(timeToCode(0.2221111)).toEqual('222ms 111us 100ns');
  expect(timeToCode(0.000001)).toEqual('1us');
  expect(timeToCode(0.000003)).toEqual('3us');
  expect(timeToCode(1.000001)).toEqual('1s 1us');
  expect(timeToCode(200.00000003)).toEqual('3m 20s 30ns');
  expect(timeToCode(0)).toEqual('0s');
});

test('Time span equality', () => {
  expect((TimeSpan.fromSeconds(0, 1)).equals(TimeSpan.fromSeconds(0, 1)))
      .toBe(true);
  expect((TimeSpan.fromSeconds(0, 1)).equals(TimeSpan.fromSeconds(0, 2)))
      .toBe(false);
  expect((TimeSpan.fromSeconds(0, 1))
             .equals(TimeSpan.fromSeconds(0, 1 + Number.EPSILON)))
      .toBe(true);
});

function d(raw: number): DurationType {
  return Duration.fromRaw(raw);
}

function t(raw: number): TimeType {
  return Time.fromRaw(raw);
}

describe('Time.delta', () => {
  it('finds the midpoint between two time values', () => {
    expect(Time.delta(t(4), t(4))).toEqual(d(0));
    expect(Time.delta(t(100), t(200))).toEqual(d(100));
    expect(Time.delta(t(200), t(100))).toEqual(d(-100));
  });
});

describe('Time.quantize', () => {
  it('rounds values down to nearest interval', () => {
    expect(Time.quantize(t(4), d(4))).toEqual(t(4));
    expect(Time.quantize(t(5), d(4))).toEqual(t(4));
    expect(Time.quantize(t(7), d(4))).toEqual(t(4));
    expect(Time.quantize(t(8), d(4))).toEqual(t(8));
    expect(Time.quantize(t(298736), d(100))).toEqual(t(298700));
  });
});

describe('Time.midpoint', () => {
  it('finds the midpoint between two time values', () => {
    expect(Time.midpoint(t(4), t(4))).toEqual(t(4));
    expect(Time.midpoint(t(100), t(200))).toEqual(t(150));
    expect(Time.midpoint(t(200), t(100))).toEqual(t(150));
  });
});

describe('Duration.bitFloor', () => {
  it('rounds values down to nearest pow2', () => {
    expect(Duration.bitFloor(d(4))).toEqual(d(4));
    expect(Duration.bitFloor(d(10))).toEqual(d(8));
    expect(Duration.bitFloor(d(16))).toEqual(d(16));
    expect(Duration.bitFloor(d(20))).toEqual(d(16));
    expect(Duration.bitFloor(d(32))).toEqual(d(32));
    expect(Duration.bitFloor(d(47))).toEqual(d(32));

    // Things start to get a little hairy close to the max safe integer size
    // of a number. This will be fixed with the move to bigint.
    expect(Duration.bitFloor(d(2251799813685248))).toEqual(d(2251799813685248));
    expect(Duration.bitFloor(d(2000000000000000))).toEqual(d(1125899906842624));
    expect(Duration.bitFloor(d(4503599627370496))).toEqual(d(4503599627370496));
    expect(Duration.bitFloor(d(4000000000000000))).toEqual(d(2251799813685248));
  });
});
