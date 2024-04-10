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

import {Time} from './time';
import {PreciseTime} from './precise_time';

// Shorthand for creating a new PreciseTime from a string.
const hpt = PreciseTime.parse;

describe('PreciseTime', () => {
  it('should normalize offset', () => {
    let time = new PreciseTime(Time(1n), 2.3);
    expect(time.base).toBe(3n);
    expect(time.fractional).toBeCloseTo(0.3);

    time = new PreciseTime(Time(1n), 1);
    expect(time.base).toBe(2n);
    expect(time.fractional).toBeCloseTo(0);
  });

  it('should create from string', () => {
    const time = hpt('136.3');
    expect(time.floor()).toBe(136n);
    expect(time.fractional).toBeCloseTo(0.3);
  });

  it('should create from negative string', () => {
    const time = hpt('-136.3');
    expect(time.floor()).toBe(-137n);
    expect(time.fractional).toBeCloseTo(0.7);
  });

  it('should create from integer string', () => {
    const time = hpt('136');
    expect(time.floor()).toBe(136n);
    expect(time.fractional).toBeCloseTo(0);
  });

  it('should normalize when offset is < 0', () => {
    const time = new PreciseTime(Time(1n), -0.4);
    expect(time.base).toBe(0n);
    expect(time.fractional).toBeCloseTo(0.6);
  });

  it('should store timestamps without losing precision', () => {
    let time = hpt('123');
    expect(time.floor()).toBe(123n);

    time = hpt('1152921504606846976');
    expect(time.floor()).toBe(1152921504606846976n);
  });

  it('should diff with another', () => {
    const result = hpt('1.3').diff(hpt('3.1'));
    expect(result).toBeCloseTo(1.8);
  });

  it('should diff with an integer time value', () => {
    expect(hpt('3.1').diffTime(Time(5n))).toBeCloseTo(1.9);
  });

  it('should detect equality', () => {
    expect(hpt('1.2').isCloseTo(hpt('1.2'))).toBe(true);
    expect(hpt('1.2').isCloseTo(hpt('5.4'))).toBe(false);
    expect(hpt('1.298234687467435').isCloseTo(hpt('1.298234687467435'))).toBe(
      true,
    );
    expect(
      hpt('1152921504606846976').isCloseTo(hpt('1152921504606846976')),
    ).toBe(true);
  });

  it('should convert to integer time values', () => {
    expect(hpt('1.2').round()).toBe(1n);
    expect(hpt('1.5').round()).toBe(2n);
    expect(hpt('1.2').floor()).toBe(1n);
    expect(hpt('1.5').floor()).toBe(1n);
    expect(hpt('1.2').ceil()).toBe(2n);
    expect(hpt('1.5').ceil()).toBe(2n);
  });

  it('should convert to string', () => {
    expect(hpt('1.3').toString()).toBe('1.3');
    expect(hpt('12983423847.332533').toString()).toBe('12983423847.332533');
    expect(hpt('234').toString()).toBe('234');
  });
});
