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

import {hueForValue} from './base_counter_track';

describe('hueForValue', () => {
  test('<= 1K', () => {
    expect(hueForValue(1)).toBe(180);
    expect(hueForValue(1e1)).toBe(180);
    expect(hueForValue(1e2)).toBe(180);
    expect(hueForValue(1e3)).toBe(180);
  });

  test('1K < x <= 1M', () => {
    expect(hueForValue(1e4)).toBe(120);
    expect(hueForValue(1e5)).toBe(60);
    expect(hueForValue(1e6)).toBe(0);
  });

  test('1M < x <= 1G', () => {
    expect(hueForValue(1e7)).toBe(300);
    expect(hueForValue(1e8)).toBe(240);
    expect(hueForValue(1e9)).toBe(180);
  });

  test('> 1G', () => {
    expect(hueForValue(1e10)).toBe(180);
    expect(hueForValue(1e11)).toBe(180);
    expect(hueForValue(1e12)).toBe(180);
  });
});
