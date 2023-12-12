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

import {Color} from '../color';
import {
  ColorPalette,
  ColorScheme,
  makeColorScheme,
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
  return makeColorScheme(base);
});

// Selects a predictable color scheme from a palette of material design colors,
// based on a string seed.
function colorForString(seed: string): ColorScheme {
  const colorIdx = hash(seed, MD_PALETTE.length);
  return MD_PALETTE[colorIdx];
}

export const consistentColors: ColorPalette = {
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
    return colorForString(tid.toString());
  },

  colorForThread: function(thread?: {pid?: number|undefined; tid: number;}):
      ColorScheme {
        if (thread === undefined) {
          return GRAY;
        }
        const tid = thread.pid ? thread.pid : thread.tid;
        return colorForString(tid.toString());
      },

  colorForCpu: function(cpu: number): Color {
    const index = (cpu + 8) % MD_PALETTE.length;
    return MD_PALETTE[index].base;
  },

  colorForSlice: function(sliceName: string): ColorScheme {
    const name = sliceName.replace(/( )?\d+/g, '');
    return colorForString(name);
  },

  colorForFtrace: function(name: string): ColorScheme {
    return colorForString(name);
  },

  colorForSample: function(callsiteId: number, isHovered: boolean): string {
    const color = colorForString(String(callsiteId));
    return isHovered ? color.lowlight.cssString : color.base.cssString;
  },

  randomColor: function(): string {
    const rand = Math.floor(Math.random() * MD_PALETTE.length);
    return MD_PALETTE[rand].base.cssString;
  },
};
