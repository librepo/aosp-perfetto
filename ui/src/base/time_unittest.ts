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

import {Duration, Time, Timecode} from '../base/time';

const d = Duration;

test('Duration.format', () => {
  expect(Duration.format(d(0n))).toEqual('0s');
  expect(Duration.format(d(3_000_000_000n))).toEqual('3s');
  expect(Duration.format(d(60_000_000_000n))).toEqual('1m');
  expect(Duration.format(d(63_000_000_000n))).toEqual('1m 3s');
  expect(Duration.format(d(63_200_000_000n))).toEqual('1m 3s 200ms');
  expect(Duration.format(d(63_222_100_000n))).toEqual('1m 3s 222ms 100us');
  expect(Duration.format(d(63_222_111_100n))).toEqual(
    '1m 3s 222ms 111us 100ns',
  );
  expect(Duration.format(d(222_111_100n))).toEqual('222ms 111us 100ns');
  expect(Duration.format(d(1_000n))).toEqual('1us');
  expect(Duration.format(d(3_000n))).toEqual('3us');
  expect(Duration.format(d(1_000_001_000n))).toEqual('1s 1us');
  expect(Duration.format(d(200_000_000_030n))).toEqual('3m 20s 30ns');
  expect(Duration.format(d(3_600_000_000_000n))).toEqual('1h');
  expect(Duration.format(d(3_600_000_000_001n))).toEqual('1h 1ns');
  expect(Duration.format(d(86_400_000_000_000n))).toEqual('24h');
  expect(Duration.format(d(86_400_000_000_001n))).toEqual('24h 1ns');
  expect(Duration.format(d(31_536_000_000_000_000n))).toEqual('8,760h');
  expect(Duration.format(d(31_536_000_000_000_001n))).toEqual('8,760h 1ns');
});

test('Duration.humanise', () => {
  expect(Duration.humanise(d(0n))).toEqual('0s');
  expect(Duration.humanise(d(123n))).toEqual('123ns');
  expect(Duration.humanise(d(1_234n))).toEqual('1.2us');
  expect(Duration.humanise(d(12_345n))).toEqual('12.3us');
  expect(Duration.humanise(d(3_000_000_000n))).toEqual('3s');
  expect(Duration.humanise(d(60_000_000_000n))).toEqual('60s');
  expect(Duration.humanise(d(63_000_000_000n))).toEqual('63s');
  expect(Duration.humanise(d(63_200_000_000n))).toEqual('63.2s');
  expect(Duration.humanise(d(63_222_100_000n))).toEqual('63.2s');
  expect(Duration.humanise(d(63_222_111_100n))).toEqual('63.2s');
  expect(Duration.humanise(d(222_111_100n))).toEqual('222.1ms');
  expect(Duration.humanise(d(1_000n))).toEqual('1us');
  expect(Duration.humanise(d(3_000n))).toEqual('3us');
  expect(Duration.humanise(d(1_000_001_000n))).toEqual('1s');
  expect(Duration.humanise(d(200_000_000_030n))).toEqual('200s');
  expect(Duration.humanise(d(3_600_000_000_000n))).toEqual('3600s');
  expect(Duration.humanise(d(86_400_000_000_000n))).toEqual('86400s');
  expect(Duration.humanise(d(31_536_000_000_000_000n))).toEqual('31536000s');
});

test('Duration.fromMillis', () => {
  expect(Duration.fromMillis(123.456789)).toEqual(123456789n);
  expect(Duration.fromMillis(123.4567895)).toEqual(123456789n);
  expect(Duration.fromMillis(0.0000001)).toEqual(0n);
});

test('timecode', () => {
  expect(new Timecode(Time(0n)).toString(' ')).toEqual('00:00:00.000 000 000');
  expect(new Timecode(Time(123n)).toString(' ')).toEqual(
    '00:00:00.000 000 123',
  );
  expect(new Timecode(Time(60_000_000_000n)).toString(' ')).toEqual(
    '00:01:00.000 000 000',
  );
  expect(new Timecode(Time(12_345_678_910n)).toString(' ')).toEqual(
    '00:00:12.345 678 910',
  );
  expect(new Timecode(Time(86_400_000_000_000n)).toString(' ')).toEqual(
    '1d00:00:00.000 000 000',
  );
  expect(new Timecode(Time(31_536_000_000_000_000n)).toString(' ')).toEqual(
    '365d00:00:00.000 000 000',
  );
  expect(new Timecode(Time(-123n)).toString(' ')).toEqual(
    '-00:00:00.000 000 123',
  );
});
