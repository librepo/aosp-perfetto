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

import {Color, HSLColor, HSLuvColor} from './color';

// This file defines some opinionated colors and provides functions to access
// random but predictable colors based on string ids, as well as standardized
// ways to access colors for for core objects such as slices and thread states.

// We actually have four different color palettes:
// - materialColor(string)
// - proceduralColor(string)
// - hueForCpu(string)
// - randomColor()  <-- This one is a bit different as it's not seeded with a
//                      string but it's using a different palette.
//
// It would be nice to combine these into one and just use a single palette in
// the future. However, Changing colors is difficult as folks get used to
// certain slices being certain colors.


// Defines a collection of colors which can be used for various UI elements.
export interface ColorPack {
  readonly primary: Color;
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

const MD_PALETTE: ColorPack[] = MD_PALETTE_RAW.map((color) => {
  const base = color.lighten(10, 60).desaturate(20);
  return {
    primary: base,
    variant: color.lighten(30, 80).desaturate(20),
  };
});

// Create a color pack based off a single color, which defines the variant color
// as a slightly darker and more saturated version of the base color.
export function makeColorPack(base: Color): ColorPack {
  return {
    primary: base,
    variant: base.darken(15).saturate(15),
  };
}

export const GRAY_COLOR = makeColorPack(new HSLColor({
  h: 0,
  s: 0,
  l: 62,
}));

// A piece of wisdom from a long forgotten blog post: "Don't make
// colors you want to change something normal like grey."
export const UNEXPECTED_PINK_COLOR = makeColorPack(new HSLColor({
  h: 330,
  s: 100,
  l: 70,
}));

const DESAT_RED = makeColorPack(new HSLColor({
  h: 3,
  s: 30,
  l: 49,
}));

const DARK_GREEN = makeColorPack(new HSLColor({
  h: 120,
  s: 44,
  l: 34,
}));

const LIME_GREEN = makeColorPack(new HSLColor({
  h: 75,
  s: 55,
  l: 47,
}));

const TRANSPARENT_WHITE = makeColorPack(new HSLColor(
    {
      h: 0,
      s: 1,
      l: 97,
    },
    0.55));

const ORANGE = makeColorPack(new HSLColor({
  h: 36,
  s: 100,
  l: 50,
}));

const INDIGO = makeColorPack(new HSLColor({
  h: 231,
  s: 48,
  l: 48,
}));

export const DISABLED_GRAY = new HSLColor({h: 0, s: 0, l: 90});

// Generate a random but deterministic color from a string using the material
// design color palette.
export function materialColor(identifier: string): ColorPack {
  const colorIdx = hash(identifier, MD_PALETTE.length);
  return MD_PALETTE[colorIdx];
}

const proceduralColorCache = new Map<string, ColorPack>();

// Generate a random but deterministic color from a string using a procedural
// color palette. This palette differs from the MD color palette as it has more
// colors.
// The reason for its existence is for legacy reasons. Folks have gotten used to
// seeing consistent colors for slices in various parts of the UI. The MD color
// palette is used in some places and this one is used in others.
// One day we might converge and just use one, but today is not this day.
export function proceduralColor(identifier: string): ColorPack {
  const colorPack = proceduralColorCache.get(identifier);
  if (colorPack) {
    return colorPack;
  } else {
    const hue = hash(identifier, 360);
    // Saturation 100 would give the most differentiation between colors, but
    // it's garish.
    const saturation = 80;

    // Prefer using HSLuv, not the browser's built-in vanilla HSL handling. This
    // is because this function chooses hue/lightness uniform at random, but HSL
    // is not perceptually uniform.
    // See https://www.boronine.com/2012/03/26/Color-Spaces-for-Human-Beings/.
    const primary = new HSLuvColor(
        {h: hue, s: saturation, l: hash(identifier + 'x', 40) + 40});
    const variant = new HSLuvColor({h: hue, s: saturation, l: 30});
    const colorPack: ColorPack = {primary, variant};

    proceduralColorCache.set(identifier, colorPack);

    return colorPack;
  }
}

export function colorForState(state: string): ColorPack {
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

export function colorForTid(tid: number): ColorPack {
  return materialColor(tid.toString());
}

export function colorForThread(thread?: {pid?: number, tid: number}):
    ColorPack {
  if (thread === undefined) {
    return GRAY_COLOR;
  }
  const tid = thread.pid ? thread.pid : thread.tid;
  return colorForTid(tid);
}

export function hueForCpu(cpu: number): number {
  return (128 + (32 * cpu)) % 256;
}

// 40 different random hues 9 degrees apart.
export function randomColor(): string {
  const hue = Math.floor(Math.random() * 40) * 9;
  return '#' + hsl.hex([hue, 90, 30]);
}

export function getColorForSlice(sliceName: string): ColorPack {
  const name = sliceName.replace(/( )?\d+/g, '');
  return proceduralColor(name);
}

export function textStyleForColor(color: Color): string {
  // The traditional procedure was to render text as a dark grey when the
  // background is light, but this doesn't provide very good contrast against a
  // lot of marginal colors.
  // I.e. `return color.isLight ? '#404040' : 'white';`

  // Prefer black text on light backgrounds for readability.
  return color.isLight ? 'black' : 'white';
}
