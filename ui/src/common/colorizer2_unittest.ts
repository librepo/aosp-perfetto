// Copyright (C) 2021 The Android Open Source Project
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

import {Color, hues, Palette, StaticPalette} from './colorizer2';

test('the same number maps to the same color', () => {
  const palette: Palette = new StaticPalette(hues(10, {h: 0, s: 50, l: 50}));
  const a: Color = palette.getColor(1);
  const b: Color = palette.getColor(1);
  expect(a).toEqual(b);
});

test('diffrent number maps to diffrent color', () => {
  const palette: Palette = new StaticPalette(hues(10, {h: 0, s: 50, l: 50}));
  const a: Color = palette.getColor(1);
  const b: Color = palette.getColor(2);
  expect(a).not.toEqual(b);
});
