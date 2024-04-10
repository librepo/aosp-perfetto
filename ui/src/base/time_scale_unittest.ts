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

import {Duration, Time} from './time';
import {PreciseTime} from './precise_time';

import {TimeScale} from './time_scale';
import {PreciseTimeInterval} from '../frontend/precise_time_interval';

describe('TimeScale', () => {
  const start = new PreciseTime(Time(40n));
  const window = PreciseTimeInterval.after(start, 100);
  const ts = new TimeScale(window, 200, 1000);

  it('converts time values to pixels', () => {
    expect(ts.timeToPx(Time(40n))).toEqual(200);
    expect(ts.timeToPx(Time(140n))).toEqual(1000);
    expect(ts.timeToPx(Time(90n))).toEqual(600);

    expect(ts.timeToPx(Time(240n))).toEqual(1800);
    expect(ts.timeToPx(Time(-60n))).toEqual(-600);
  });

  it('converts pixels to HPTime objects', () => {
    let result = ts.pxToHpTime(200);
    expect(result.floor()).toEqual(40n);
    expect(result.fractional).toBeCloseTo(0);

    result = ts.pxToHpTime(1000);
    expect(result.floor()).toEqual(140n);
    expect(result.fractional).toBeCloseTo(0);

    result = ts.pxToHpTime(600);
    expect(result.floor()).toEqual(90n);
    expect(result.fractional).toBeCloseTo(0);

    result = ts.pxToHpTime(1800);
    expect(result.floor()).toEqual(240n);
    expect(result.fractional).toBeCloseTo(0);

    result = ts.pxToHpTime(-600);
    expect(result.floor()).toEqual(-60n);
    expect(result.fractional).toBeCloseTo(0);
  });

  it('converts durations to pixels', () => {
    expect(ts.durationToPx(Duration(0n))).toEqual(0);
    expect(ts.durationToPx(Duration(1n))).toEqual(8);
    expect(ts.durationToPx(Duration(1000n))).toEqual(8000);
  });

  it('converts pixel deltas to durations', () => {
    expect(ts.pxDeltaToDuration(0)).toBeCloseTo(0);
    expect(ts.pxDeltaToDuration(1)).toBeCloseTo(0.125);
    expect(ts.pxDeltaToDuration(100)).toBeCloseTo(12.5);
  });
});
