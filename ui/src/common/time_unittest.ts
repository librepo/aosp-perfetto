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

import {globals} from '../frontend/globals';
import {createEmptyState} from './empty_state';
import {
  DurationFormatOpts,
  formatDuration,
  formatTimestamp,
  TimeFormatOpts,
  TPTime,
  TPTimeSpan,
} from './time';

beforeAll(() => {
  globals.state = createEmptyState();
  globals.state.traceTime.start = 0n;
});

test.skip('formatTimestamp with units', () => {
  const opts: TimeFormatOpts = {units: true};
  expect(formatTimestamp(0n, opts)).toEqual('0s');
  expect(formatTimestamp(123n, opts)).toEqual('123ns');
  expect(formatTimestamp(1_234n, opts)).toEqual('1us 234ns');
  expect(formatTimestamp(12_345n, opts)).toEqual('12us 345ns');
  expect(formatTimestamp(3_000_000_000n, opts)).toEqual('3s');
  expect(formatTimestamp(60_000_000_000n, opts)).toEqual('1m');
  expect(formatTimestamp(63_000_000_000n, opts)).toEqual('1m 3s');
  expect(formatTimestamp(63_200_000_000n, opts)).toEqual('1m 3s 200ms');
  expect(formatTimestamp(63_222_100_000n, opts)).toEqual('1m 3s 222ms 100us');
  expect(formatTimestamp(63_222_111_100n, opts))
      .toEqual('1m 3s 222ms 111us 100ns');
  expect(formatTimestamp(222_111_100n, opts)).toEqual('222ms 111us 100ns');
  expect(formatTimestamp(1_000n, opts)).toEqual('1us');
  expect(formatTimestamp(3_000n, opts)).toEqual('3us');
  expect(formatTimestamp(1_000_001_000n, opts)).toEqual('1s 1us');
  expect(formatTimestamp(200_000_000_030n, opts)).toEqual('3m 20s 30ns');
  expect(formatTimestamp(3_600_000_000_000n, opts)).toEqual('60m');
  expect(formatTimestamp(3_600_000_000_001n, opts)).toEqual('60m 1ns');
  expect(formatTimestamp(86_400_000_000_000n, opts)).toEqual('1,440m');
  expect(formatTimestamp(86_400_000_000_001n, opts)).toEqual('1,440m 1ns');
  expect(formatTimestamp(31_536_000_000_000_000n, opts)).toEqual('525,600m');
  expect(formatTimestamp(31_536_000_000_000_001n, opts))
      .toEqual('525,600m 1ns');
});

test.skip('formatTimestamp without units', () => {
  const opts: TimeFormatOpts = {units: false};
  expect(formatTimestamp(0n, opts)).toEqual('0.000 000 000');
  expect(formatTimestamp(123n, opts)).toEqual('0.000 000 123');
  expect(formatTimestamp(1_234n, opts)).toEqual('0.000 001 234');
  expect(formatTimestamp(12_345n, opts)).toEqual('0.000 012 345');
  expect(formatTimestamp(3_000_000_000n, opts)).toEqual('3.000 000 000');
  expect(formatTimestamp(60_000_000_000n, opts)).toEqual('60.000 000 000');
  expect(formatTimestamp(63_000_000_000n, opts)).toEqual('63.000 000 000');
  expect(formatTimestamp(63_200_000_000n, opts)).toEqual('63.200 000 000');
  expect(formatTimestamp(63_222_100_000n, opts)).toEqual('63.222 100 000');
  expect(formatTimestamp(63_222_111_100n, opts)).toEqual('63.222 111 100');
  expect(formatTimestamp(222_111_100n, opts)).toEqual('0.222 111 100');
  expect(formatTimestamp(1_000n, opts)).toEqual('0.000 001 000');
  expect(formatTimestamp(3_000n, opts)).toEqual('0.000 003 000');
  expect(formatTimestamp(1_000_001_000n, opts)).toEqual('1.000 001 000');
  expect(formatTimestamp(200_000_000_030n, opts)).toEqual('200.000 000 030');
  expect(formatTimestamp(3_600_000_000_000n, opts)).toEqual('3600.000 000 000');
  expect(formatTimestamp(86_400_000_000_000n, opts))
      .toEqual('86400.000 000 000');
  expect(formatTimestamp(86_400_000_000_001n, opts))
      .toEqual('86400.000 000 001');
  expect(formatTimestamp(31_536_000_000_000_000n, opts))
      .toEqual('31536000.000 000 000');
  expect(formatTimestamp(31_536_000_000_000_001n, opts))
      .toEqual('31536000.000 000 001');
});

test.skip('formatDuration short mode', () => {
  const opts: DurationFormatOpts = {mode: 'short'};
  expect(formatDuration(0n, opts)).toEqual('0 s');
  expect(formatDuration(123n, opts)).toEqual('123 ns');
  expect(formatDuration(1_234n, opts)).toEqual('1.2 us');
  expect(formatDuration(12_345n, opts)).toEqual('12.3 us');
  expect(formatDuration(3_000_000_000n, opts)).toEqual('3 s');
  expect(formatDuration(60_000_000_000n, opts)).toEqual('60 s');
  expect(formatDuration(63_000_000_000n, opts)).toEqual('63 s');
  expect(formatDuration(63_200_000_000n, opts)).toEqual('63.2 s');
  expect(formatDuration(63_222_100_000n, opts)).toEqual('63.2 s');
  expect(formatDuration(63_222_111_100n, opts)).toEqual('63.2 s');
  expect(formatDuration(222_111_100n, opts)).toEqual('222.1 ms');
  expect(formatDuration(1_000n, opts)).toEqual('1 us');
  expect(formatDuration(3_000n, opts)).toEqual('3 us');
  expect(formatDuration(1_000_001_000n, opts)).toEqual('1 s');
  expect(formatDuration(200_000_000_030n, opts)).toEqual('200 s');
  expect(formatDuration(3_600_000_000_000n, opts)).toEqual('3600 s');
  expect(formatDuration(86_400_000_000_000n, opts)).toEqual('86400 s');
  expect(formatDuration(31_536_000_000_000_000n, opts)).toEqual('31536000 s');
});

function mkSpan(start: TPTime, end: TPTime) {
  return new TPTimeSpan(start, end);
}

describe('TPTimeSpan', () => {
  it('throws when start is later than end', () => {
    expect(() => mkSpan(1n, 0n)).toThrow();
  });

  it('can calc duration', () => {
    expect(mkSpan(10n, 20n).duration).toBe(10n);
  });

  it('can calc midpoint', () => {
    expect(mkSpan(10n, 20n).midpoint).toBe(15n);
    expect(mkSpan(10n, 19n).midpoint).toBe(14n);
    expect(mkSpan(10n, 10n).midpoint).toBe(10n);
  });

  it('can be compared', () => {
    const x = mkSpan(10n, 20n);
    expect(x.equals(mkSpan(10n, 20n))).toBeTruthy();
    expect(x.equals(mkSpan(11n, 20n))).toBeFalsy();
    expect(x.equals(mkSpan(10n, 19n))).toBeFalsy();
  });

  it('checks containment', () => {
    const x = mkSpan(10n, 20n);

    expect(x.contains(9n)).toBeFalsy();
    expect(x.contains(10n)).toBeTruthy();
    expect(x.contains(15n)).toBeTruthy();
    expect(x.contains(20n)).toBeFalsy();
    expect(x.contains(21n)).toBeFalsy();

    expect(x.contains(mkSpan(12n, 18n))).toBeTruthy();
    expect(x.contains(mkSpan(5n, 25n))).toBeFalsy();
    expect(x.contains(mkSpan(5n, 15n))).toBeFalsy();
    expect(x.contains(mkSpan(15n, 25n))).toBeFalsy();
    expect(x.contains(mkSpan(0n, 10n))).toBeFalsy();
    expect(x.contains(mkSpan(20n, 30n))).toBeFalsy();
  });

  it('checks intersection', () => {
    const x = mkSpan(10n, 20n);

    expect(x.intersects(mkSpan(0n, 10n))).toBeFalsy();
    expect(x.intersects(mkSpan(5n, 15n))).toBeTruthy();
    expect(x.intersects(mkSpan(12n, 18n))).toBeTruthy();
    expect(x.intersects(mkSpan(15n, 25n))).toBeTruthy();
    expect(x.intersects(mkSpan(20n, 30n))).toBeFalsy();
    expect(x.intersects(mkSpan(5n, 25n))).toBeTruthy();
  });

  it('can add', () => {
    const x = mkSpan(10n, 20n);
    expect(x.add(5n)).toEqual(mkSpan(15n, 25n));
  });

  it('can pad', () => {
    const x = mkSpan(10n, 20n);
    expect(x.pad(5n)).toEqual(mkSpan(5n, 25n));
  });
});
