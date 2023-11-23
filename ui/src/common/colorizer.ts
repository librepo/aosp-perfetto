// Copyright (C) 2019 The Android Open Source Project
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

import {hash} from '../common/hash';
import {featureFlags} from '../core/feature_flags';

import {Color, HSLColor, HSLuvColor} from './color';

// This file defines some opinionated colors and provides functions to access
// random but predictable colors based on a seed, as well as standardized ways
// to access colors for core objects such as slices and thread states.

// We have, over the years, accumulated a number of different color palettes
// which are used for different parts of the UI.
// It would be nice to combine these into a single palette in the future, but
// changing colors is difficult especially for slice colors, as folks get used
// to certain slices being certain colors and are resistant to change.
// However we do it, we should make it possible for folks to switch back the a
// previous palette, or define their own.

const USE_CONSISTENT_COLORS = featureFlags.register({
  id: 'useConsistentColors',
  name: 'Use common color palette for timeline elements',
  description: 'Use the same color palette for all timeline elements.',
  defaultValue: false,
});

// |ColorScheme| defines a collection of colors which can be used for various UI
// elements. In the future we would expand this interface to include light and
// dark variants.
export interface ColorScheme {
  // The base color to be used for the bulk of the element.
  readonly base: Color;

  // A variant on the base color, commonly used for highlighting.
  readonly variant: Color;
}

const MD_PALETTE_RAW: Color[] = [
  new HSLColor({h: 4, s: 90, l: 58}),
  new HSLColor({h: 340, s: 82, l: 52}),
  new HSLColor({h: 291, s: 64, l: 42}),
  new HSLColor({h: 262, s: 52, l: 47}),
  new HSLColor({h: 231, s: 48, l: 48}),
  new HSLColor({h: 207, s: 90, l: 54}),
  new HSLColor({h: 199, s: 98, l: 48}),
  new HSLColor({h: 187, s: 100, l: 42}),
  new HSLColor({h: 174, s: 100, l: 29}),
  new HSLColor({h: 122, s: 39, l: 49}),
  new HSLColor({h: 88, s: 50, l: 53}),
  new HSLColor({h: 66, s: 70, l: 54}),
  new HSLColor({h: 45, s: 100, l: 51}),
  new HSLColor({h: 36, s: 100, l: 50}),
  new HSLColor({h: 14, s: 100, l: 57}),
  new HSLColor({h: 16, s: 25, l: 38}),
  new HSLColor({h: 200, s: 18, l: 46}),
  new HSLColor({h: 54, s: 100, l: 62}),
];

const MD_PALETTE: ColorScheme[] = MD_PALETTE_RAW.map((color) => {
  return {
    base: color.lighten(10, 60).desaturate(20),
    variant: color.lighten(30, 80).desaturate(20),
  };
});

// Create a color scheme based on a single color, which defines the variant
// color as a slightly darker and more saturated version of the base color.
export function makeColorScheme(base: Color): ColorScheme {
  return {
    base,
    variant: base.darken(15).saturate(15),
  };
}

export const GRAY_COLOR = makeColorScheme(new HSLColor({
  h: 0,
  s: 0,
  l: 62,
}));

// A piece of wisdom from a long forgotten blog post: "Don't make
// colors you want to change something normal like grey."
export const UNEXPECTED_PINK_COLOR = makeColorScheme(new HSLColor({
  h: 330,
  s: 100,
  l: 70,
}));

const DESAT_RED = makeColorScheme(new HSLColor({
  h: 3,
  s: 30,
  l: 49,
}));

const DARK_GREEN = makeColorScheme(new HSLColor({
  h: 120,
  s: 44,
  l: 34,
}));

const LIME_GREEN = makeColorScheme(new HSLColor({
  h: 75,
  s: 55,
  l: 47,
}));

const TRANSPARENT_WHITE = makeColorScheme(new HSLColor(
    {
      h: 0,
      s: 1,
      l: 97,
    },
    0.55));

const ORANGE = makeColorScheme(new HSLColor({
  h: 36,
  s: 100,
  l: 50,
}));

const INDIGO = makeColorScheme(new HSLColor({
  h: 231,
  s: 48,
  l: 48,
}));

export const GRAY = new HSLColor({h: 0, s: 0, l: 90});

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
    const primary =
        new HSLuvColor({h: hue, s: saturation, l: hash(seed + 'x', 40) + 40});
    const variant = new HSLuvColor({h: hue, s: saturation, l: 30});
    const colorPack: ColorScheme = {base: primary, variant};

    proceduralColorCache.set(seed, colorPack);

    return colorPack;
  }
}

export function colorForState(state: string): ColorScheme {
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
}

export function colorForTid(tid: number): ColorScheme {
  return materialColorScheme(tid.toString());
}

export function colorForThread(thread?: {pid?: number, tid: number}):
    ColorScheme {
  if (thread === undefined) {
    return GRAY_COLOR;
  }
  const tid = thread.pid ? thread.pid : thread.tid;
  return colorForTid(tid);
}

export function colorForCpu(cpu: number): Color {
  if (USE_CONSISTENT_COLORS.get()) {
    return materialColorScheme(cpu.toString()).base;
  } else {
    const hue = (128 + (32 * cpu)) % 256;
    return new HSLColor({h: hue, s: 50, l: 50});
  }
}

export function randomColor(): string {
  const rand = Math.random();
  if (USE_CONSISTENT_COLORS.get()) {
    return materialColorScheme(rand.toString()).base.cssString;
  } else {
    // 40 different random hues 9 degrees apart.
    const hue = Math.floor(rand * 40) * 9;
    return '#' + hsl.hex([hue, 90, 30]);
  }
}

export function getColorForSlice(sliceName: string): ColorScheme {
  const name = sliceName.replace(/( )?\d+/g, '');
  if (USE_CONSISTENT_COLORS.get()) {
    return materialColorScheme(name);
  } else {
    return proceduralColorScheme(name);
  }
}

export function colorForFtrace(name: string): ColorScheme {
  return materialColorScheme(name);
}

export function colorForSample(callsiteId: number, isHovered: boolean): string {
  let colorScheme;
  if (USE_CONSISTENT_COLORS.get()) {
    colorScheme = materialColorScheme(String(callsiteId));
  } else {
    colorScheme = proceduralColorScheme(String(callsiteId));
  }

  return isHovered ? colorScheme.variant.cssString : colorScheme.base.cssString;
}

export function textStyleForColor(color: Color): string {
  // The traditional procedure was to render text as a dark grey when the
  // background is light, but this doesn't provide very good contrast against a
  // lot of marginal colors.
  // I.e. `return color.isLight ? '#404040' : 'white';`

  // Prefer black text on light backgrounds for readability.
  return color.isLight ? 'black' : 'white';
}
