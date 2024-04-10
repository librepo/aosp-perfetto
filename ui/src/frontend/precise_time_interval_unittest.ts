// Copyright (C) 2024 The Android Open Source Project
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

import {PreciseTime} from '../base/precise_time';
import {Time} from '../base/time';
import {PreciseTimeInterval} from './precise_time_interval';

// Shorthand for creating time objects.
const t = Time;
const pt = PreciseTime.parse;
const pti = PreciseTimeInterval;

describe('PreciseTimeInterval', () => {
  test('creates a PreciseTimeInterval correctly', () => {
    const start = pt('0.5');
    const end = pt('10.5');
    const window = pti.fromEndpoints(start, end);

    expect(window.start).toEqual(start);
    expect(window.end).toEqual(end);
    expect(window.duration).toBeCloseTo(10);
  });

  it('overlaps', () => {
    expect(pti.after(pt('0'), 5).overlaps(t(5n), t(10n))).toBe(false);
    expect(pti.after(pt('0'), 5.1).overlaps(t(5n), t(10n))).toBe(true);
    expect(pti.after(pt('9.9'), 5).overlaps(t(5n), t(10n))).toBe(true);
    expect(pti.after(pt('10'), 5).overlaps(t(5n), t(10n))).toBe(false);

    expect(pti.after(pt('0'), 15).overlaps(t(5n), t(10n))).toBe(true);
  });

  it('ensures min duration', () => {
    const window = pti.after(pt('0'), 5);
    const clamped = window.ensureMinDuration(10);

    expect(clamped.duration).toBe(10);
  });

  it('pads', () => {
    const window = pti.after(pt('0'), 10);
    const padded = window.expand(5);

    expect(padded.duration).toBe(20);
    expect(padded.start.floor()).toBe(-5n);
    expect(padded.start.fractional).toBeCloseTo(0);
    expect(padded.end.floor()).toBe(15n);
    expect(padded.end.fractional).toBeCloseTo(0);
  });

  it('translates', () => {
    const window = pti.after(pt('0'), 10);
    const panned = window.translate(5);

    expect(panned.start.isCloseTo(pt('5'))).toBe(true);
    expect(panned.end.isCloseTo(pt('15'))).toBe(true);
  });

  it('scales', () => {
    const start = pt('0');
    const end = pt('20');
    const window = pti.fromEndpoints(start, end);
    const center = pt('10');
    const zoomed = window.scale(0.5, center, 1);

    expect(zoomed.duration).toBeCloseTo(10);
    expect(zoomed.start.floor()).toBe(5n);
    expect(zoomed.start.fractional).toBeCloseTo(0);
    expect(zoomed.end.floor()).toBe(15n);
    expect(zoomed.end.fractional).toBeCloseTo(0);
  });

  test('containment', () => {
    expect(pti.after(pt('0'), 5).contains(t(5n))).toBe(false);
    expect(pti.after(pt('0'), 5.1).contains(t(5n))).toBe(true);
    expect(pti.after(pt('4.9'), 5).contains(t(5n))).toBe(true);
    expect(pti.after(pt('5'), 5).contains(t(5n))).toBe(true);
    expect(pti.after(pt('5.1'), 5).contains(t(5n))).toBe(false);
  });

  test('equality', () => {
    const window1 = pti.after(pt('0'), 10);
    const window2 = pti.after(pt('0'), 10);
    const window3 = pti.after(pt('5'), 15);

    expect(window1.equals(window2)).toBe(true);
    expect(window1.equals(window3)).toBe(false);
  });

  it('centers time window on a given time span', () => {
    const window = pti.after(pt('0'), 10);
    const centeredWindow = window.centerOnSpan(t(10n), t(30n));

    // Should be centered on 20 with 5 either side
    expect(centeredWindow.start.floor()).toBe(15n);
    expect(centeredWindow.start.fractional).toBe(0);

    // Duration should be the same
    expect(centeredWindow.duration).toBe(10);
  });

  it('fits within a larger span', () => {
    const window = pti.after(pt('0'), 10);
    const adjustedWindow = window.fitWithin(t(10n), t(30n));

    // Should be centered on 20 with 5 either side
    expect(adjustedWindow.start.floor()).toBe(10n);
    expect(adjustedWindow.start.fractional).toBe(0);

    // Duration should be the same
    expect(adjustedWindow.duration).toBe(10);
  });

  it('fits within a smaller span', () => {
    const window = pti.after(pt('0'), 10);
    const adjustedWindow = window.fitWithin(t(10n), t(11n));

    // Should be centered on 20 with 5 either side
    expect(adjustedWindow.start.floor()).toBe(10n);
    expect(adjustedWindow.start.fractional).toBe(0);
    expect(adjustedWindow.duration).toBe(1);
  });
});
