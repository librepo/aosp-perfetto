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

import {Color, HSLColor} from './color';

// 128 would provide equal weighting between dark and light text, but we want to
// slightly prefer light text for stylistic reasons.
// 140 means we must be brighter on average before switching to dark text.
const PERCEIVED_BRIGHTNESS_LIMIT = 180;

// Abstraction layer for fetching semantically appropriate colours.
export interface ColorPalette {
  colorForState(state: string): ColorScheme;
  colorForTid(tid: number): ColorScheme;
  colorForThread(thread?: {pid?: number, tid: number}): ColorScheme;
  colorForCpu(cpu: number): Color;
  colorForSlice(sliceName: string): ColorScheme;
  colorForFtrace(name: string): ColorScheme;
  colorForSample(callsiteId: number, isHovered: boolean): string;
  randomColor(): string;
}

// Defines a color and slight variations on that color.
export interface ColorScheme {
  // The base color to be used for the bulk of the element.
  readonly base: Color;

  // Variants of the base color.
  readonly lowlight: Color;
  readonly highlight: Color;

  // A contrasting foreground color.
  readonly foreground: Color;

  // Grayed-out color & foreground to represent a disabled state.
  readonly disabled: Color;
  readonly disabledForeground: Color;
}

export const WHITE_COLOR = new HSLColor([0, 0, 100]);
export const BLACK_COLOR = new HSLColor([0, 0, 0]);
export const GRAY_COLOR = new HSLColor([0, 0, 90]);

// Create a color scheme based on a single color, automatically calculating
// variants and foreground color.
export function makeColorScheme(
    base: Color, darker?: Color, lighter?: Color): ColorScheme {
  return {
    base,
    lowlight: darker ?? base.darken(15),
    highlight: lighter ?? base.lighten(15),
    disabled: GRAY_COLOR,
    foreground: base.perceivedBrightness >= PERCEIVED_BRIGHTNESS_LIMIT ?
        BLACK_COLOR :
        WHITE_COLOR,
    disabledForeground: WHITE_COLOR,  // Low contrast on purpose
  };
}
