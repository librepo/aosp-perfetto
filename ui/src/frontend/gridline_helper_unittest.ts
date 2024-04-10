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

import {Duration, Time} from '../base/time';
import {TimeInterval} from '../base/time_interval';

import {getPattern, TickGenerator, TickType} from './gridline_helper';

const d = Duration;

test('gridline helper to have sensible step sizes', () => {
  expect(getPattern(d(1n))).toEqual([1n, '|']);
  expect(getPattern(d(2n))).toEqual([2n, '|:']);
  expect(getPattern(d(3n))).toEqual([5n, '|....']);
  expect(getPattern(d(4n))).toEqual([5n, '|....']);
  expect(getPattern(d(5n))).toEqual([5n, '|....']);
  expect(getPattern(d(7n))).toEqual([10n, '|....:....']);

  expect(getPattern(d(10n))).toEqual([10n, '|....:....']);
  expect(getPattern(d(20n))).toEqual([20n, '|.:.']);
  expect(getPattern(d(50n))).toEqual([50n, '|....']);

  expect(getPattern(d(100n))).toEqual([100n, '|....:....']);
});

describe('TickGenerator', () => {
  it('can generate ticks with span starting at origin', () => {
    const timeInterval = TimeInterval.fromEndpoints(Time(0n), Time(10n));
    const tickGen = new TickGenerator(timeInterval, 1);
    const expected = [
      {type: TickType.MAJOR, time: 0n},
      {type: TickType.MINOR, time: 1n},
      {type: TickType.MINOR, time: 2n},
      {type: TickType.MINOR, time: 3n},
      {type: TickType.MINOR, time: 4n},
      {type: TickType.MEDIUM, time: 5n},
      {type: TickType.MINOR, time: 6n},
      {type: TickType.MINOR, time: 7n},
      {type: TickType.MINOR, time: 8n},
      {type: TickType.MINOR, time: 9n},
    ];
    const actual = Array.from(tickGen!);
    expect(actual).toStrictEqual(expected);
  });

  it('can generate ticks when span has an offset', () => {
    const timeInterval = TimeInterval.fromEndpoints(Time(10n), Time(20n));
    const tickGen = new TickGenerator(timeInterval, 1);
    const expected = [
      {type: TickType.MAJOR, time: 10n},
      {type: TickType.MINOR, time: 11n},
      {type: TickType.MINOR, time: 12n},
      {type: TickType.MINOR, time: 13n},
      {type: TickType.MINOR, time: 14n},
      {type: TickType.MEDIUM, time: 15n},
      {type: TickType.MINOR, time: 16n},
      {type: TickType.MINOR, time: 17n},
      {type: TickType.MINOR, time: 18n},
      {type: TickType.MINOR, time: 19n},
    ];
    const actual = Array.from(tickGen!);
    expect(actual).toStrictEqual(expected);
  });

  it('can generate ticks when span is large', () => {
    const tickGen = new TickGenerator(
      TimeInterval.fromEndpoints(Time(1000000000n), Time(2000000000n)),
      1,
    );
    const expected = [
      {type: TickType.MAJOR, time: 1000000000n},
      {type: TickType.MINOR, time: 1100000000n},
      {type: TickType.MINOR, time: 1200000000n},
      {type: TickType.MINOR, time: 1300000000n},
      {type: TickType.MINOR, time: 1400000000n},
      {type: TickType.MEDIUM, time: 1500000000n},
      {type: TickType.MINOR, time: 1600000000n},
      {type: TickType.MINOR, time: 1700000000n},
      {type: TickType.MINOR, time: 1800000000n},
      {type: TickType.MINOR, time: 1900000000n},
    ];
    const actual = Array.from(tickGen!);
    expect(actual).toStrictEqual(expected);
  });

  it('throws an error when time interval is empty', () => {
    expect(() => {
      new TickGenerator(TimeInterval.EMPTY, 1);
    }).toThrow(Error);
  });

  it('throws an error when max ticks is 0', () => {
    expect(() => {
      new TickGenerator(TimeInterval.fromEndpoints(Time(0n), Time(1n)), 0);
    }).toThrow(Error);
  });
});
