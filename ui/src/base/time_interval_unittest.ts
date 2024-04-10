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

import {Duration, Time} from './time';
import {TimeInterval} from './time_interval';

// Shorthand for creating a new time from a bigint.
const t = Time;
const d = Duration;

// Shorthand for creating a new TimeInterval from two bigints.
function i(start: bigint, end: bigint) {
  return TimeInterval.fromEndpoints(t(start), t(end));
}

describe('TimeInterval', () => {
  test('duration', () => {
    expect(i(10n, 20n).duration).toBe(10n);
  });

  test('equality', () => {
    const x = i(10n, 20n);
    expect(x.equals(i(10n, 20n))).toBe(true);
    expect(x.equals(i(11n, 20n))).toBe(false);
    expect(x.equals(i(10n, 19n))).toBe(false);
  });

  test('containment', () => {
    const x = i(10n, 20n);

    expect(x.contains(t(9n))).toBe(false);
    expect(x.contains(t(10n))).toBe(true);
    expect(x.contains(t(15n))).toBe(true);
    expect(x.contains(t(20n))).toBe(false);
    expect(x.contains(t(21n))).toBe(false);

    expect(x.envelopes(t(12n), t(18n))).toBe(true);
    expect(x.envelopes(t(5n), t(25n))).toBe(false);
    expect(x.envelopes(t(5n), t(15n))).toBe(false);
    expect(x.envelopes(t(15n), t(25n))).toBe(false);
    expect(x.envelopes(t(0n), t(10n))).toBe(false);
    expect(x.envelopes(t(20n), t(30n))).toBe(false);
  });

  test('overlap', () => {
    const x = i(10n, 20n);

    expect(x.overlaps(t(0n), t(10n))).toBe(false);
    expect(x.overlaps(t(5n), t(15n))).toBe(true);
    expect(x.overlaps(t(12n), t(18n))).toBe(true);
    expect(x.overlaps(t(15n), t(25n))).toBe(true);
    expect(x.overlaps(t(20n), t(30n))).toBe(false);
    expect(x.overlaps(t(5n), t(25n))).toBe(true);
  });

  it('can add', () => {
    const x = i(10n, 20n);
    expect(x.translate(d(5n))).toEqual(i(15n, 25n));
  });

  it('can pad', () => {
    const x = i(10n, 20n);
    expect(x.expand(d(5n))).toEqual(i(5n, 25n));
  });

  it('can have 0 length', () => {
    const x = i(8n, 8n);

    // No scalar value can be contained within this interval
    expect(x.contains(t(7n))).toBe(false);
    expect(x.contains(t(8n))).toBe(false);
    expect(x.contains(t(9n))).toBe(false);

    // The only span that can be contained within a 0 length interval is itself
    expect(x.envelopes(t(8n), t(8n))).toBe(true);
  });

  it('can have negative length', () => {
    i(8n, 5n);

    // Note(stevegolton): Avoid testing spans with negative length.
    // We don't want to prohibit them from existing, but we don't want to
    // stipulate how they should work.
  });
});
