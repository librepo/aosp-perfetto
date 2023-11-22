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

import {HSLColor, hslToRGB, HSLuvColor} from './color';

describe('HSLColor', () => {
  const col = new HSLColor({h: 123, s: 66, l: 45});

  test('lighten', () => {
    expect(col.lighten(20).raw).toEqual([123, 66, 65]);
    expect(col.lighten(100).raw).toEqual([123, 66, 100]);
    expect(col.lighten(-100).raw).toEqual([123, 66, 0]);
  });

  test('saturate', () => {
    expect(col.saturate(20).raw).toEqual([123, 86, 45]);
    expect(col.saturate(100).raw).toEqual([123, 100, 45]);
    expect(col.saturate(-100).raw).toEqual([123, 0, 45]);
  });

  test('isLight', () => {
    // Test a few obviously light/dark colours.
    expect(new HSLColor({h: 0, s: 0, l: 0}).isLight).toBeFalsy();
    expect(new HSLColor({h: 0, s: 0, l: 100}).isLight).toBeTruthy();

    expect(new HSLColor({h: 0, s: 0, l: 40}).isLight).toBeFalsy();
    expect(new HSLColor({h: 0, s: 0, l: 60}).isLight).toBeTruthy();
  });
});

describe('HSLuvColor', () => {
  const col = new HSLuvColor({h: 123, s: 66, l: 45});

  test('lighten', () => {
    expect(col.lighten(20).raw).toEqual([123, 66, 65]);
    expect(col.lighten(100).raw).toEqual([123, 66, 100]);
    expect(col.lighten(-100).raw).toEqual([123, 66, 0]);
  });

  test('saturate', () => {
    expect(col.saturate(20).raw).toEqual([123, 86, 45]);
    expect(col.saturate(100).raw).toEqual([123, 100, 45]);
    expect(col.saturate(-100).raw).toEqual([123, 0, 45]);
  });

  test('isLight', () => {
    // Test a few obviously light/dark colours.
    expect(new HSLColor({h: 0, s: 0, l: 0}).isLight).toBeFalsy();
    expect(new HSLColor({h: 0, s: 0, l: 100}).isLight).toBeTruthy();

    expect(new HSLColor({h: 0, s: 0, l: 40}).isLight).toBeFalsy();
    expect(new HSLColor({h: 0, s: 0, l: 60}).isLight).toBeTruthy();
  });

  test('hslToRGB', () => {
    // Pick a few well-known conversions to check we're in the right ballpark.
    expect(hslToRGB(0, 0, 0)).toEqual([0, 0, 0]);
    expect(hslToRGB(0, 100, 50)).toEqual([255, 0, 0]);
    expect(hslToRGB(120, 100, 50)).toEqual([0, 255, 0]);
    expect(hslToRGB(240, 100, 50)).toEqual([0, 0, 255]);
  });
});
