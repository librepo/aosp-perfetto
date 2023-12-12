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

import {hsl} from 'color-convert';

import {Color, HSLColor, HSLuvColor} from '../color';
import {
  ColorPalette,
  ColorScheme,
  GRAY_COLOR,
  makeColorScheme,
  WHITE_COLOR,
} from '../color_palette';
import {hash} from '../hash';

import {MD_PALETTE_RAW} from './md_colors';
import {
  DARK_GREEN,
  DESAT_RED,
  GRAY,
  INDIGO,
  LIME_GREEN,
  ORANGE,
  TRANSPARENT_WHITE,
} from './std_colors';

const MD_PALETTE: ColorScheme[] = MD_PALETTE_RAW.map((color): ColorScheme => {
  const base = color.lighten(10, 60).desaturate(20);

  return {
    base,
    highlight: base.lighten(30, 80).desaturate(20),
    lowlight: base.darken(10, 20),
    disabled: GRAY_COLOR,
    foreground: WHITE_COLOR,
    disabledForeground: WHITE_COLOR,  // Low contrast is on purpose
  };
});

// Selects a predictable color scheme from a palette of material design colors,
// based on a string seed.
function materialColorScheme(seed: string): ColorScheme {
  const colorIdx = hash(seed, MD_PALETTE.length);
  return MD_PALETTE[colorIdx];
}

const proceduralColorCache = new Map<string, ColorScheme>();

// Procedurally generates a predictable color scheme based on a string seed.
function proceduralColorScheme(seed: string): ColorScheme {
  const colorScheme = proceduralColorCache.get(seed);
  if (colorScheme) {
    return colorScheme;
  } else {
    const hue = hash(seed, 360);
    // Saturation 100 would give the most differentiation between colors, but
    // it's garish.
    const saturation = 80;

    // Prefer using HSLuv, not the browser's built-in vanilla HSL handling. This
    // is because this function chooses hue/lightness uniform at random, but HSL
    // is not perceptually uniform.
    // See https://www.boronine.com/2012/03/26/Color-Spaces-for-Human-Beings/.
    const base =
        new HSLuvColor({h: hue, s: saturation, l: hash(seed + 'x', 40) + 40});
    const darker = new HSLuvColor({h: hue, s: saturation, l: 30});
    const colorScheme = makeColorScheme(base, darker);

    proceduralColorCache.set(seed, colorScheme);

    return colorScheme;
  }
}

export const originalColors: ColorPalette = {
  colorForState: function(state: string): ColorScheme {
    if (state === 'Running') {
      return DARK_GREEN;
    } else if (state.startsWith('Runnable')) {
      return LIME_GREEN;
    } else if (state.includes('Uninterruptible Sleep')) {
      if (state.includes('non-IO')) {
        return DESAT_RED;
      }
      return ORANGE;
    } else if (state.includes('Sleeping') || state.includes('Idle')) {
      return TRANSPARENT_WHITE;
    }
    return INDIGO;
  },

  colorForTid: function(tid: number): ColorScheme {
    return materialColorScheme(tid.toString());
  },

  colorForThread: function(thread?: {pid?: number|undefined; tid: number;}):
      ColorScheme {
        if (thread === undefined) {
          return GRAY;
        }
        const tid = thread.pid ? thread.pid : thread.tid;
        return materialColorScheme(tid.toString());
      },

  colorForCpu: function(cpu: number): Color {
    const hue = (128 + (32 * cpu)) % 256;
    return new HSLColor({h: hue, s: 50, l: 50});
  },

  colorForSlice: function(sliceName: string): ColorScheme {
    const name = sliceName.replace(/( )?\d+/g, '');
    return proceduralColorScheme(name);
  },

  colorForFtrace: function(name: string): ColorScheme {
    return materialColorScheme(name);
  },

  colorForSample: function(callsiteId: number, isHovered: boolean): string {
    const color = proceduralColorScheme(String(callsiteId));
    return isHovered ? color.lowlight.cssString : color.base.cssString;
  },

  randomColor: function(): string {
    const rand = Math.random();
    // 40 different random hues 9 degrees apart.
    const hue = Math.floor(rand * 40) * 9;
    return '#' + hsl.hex([hue, 90, 30]);
  },
};
