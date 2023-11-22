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

import {hsluvToHex, hsluvToRgb} from 'hsluv';

import {clamp} from '../base/math_utils';

const LIGHTNESS_MIN = 0;
const LIGHTNESS_MAX = 100;

const SATURATION_MIN = 0;
const SATURATION_MAX = 100;

// Most color formats can be defined using 3 numbers, and the ordering is
// relatively standardized, so a tuple works well as a compact way to define
// colors.
// E.g. HSL, RGB
type ColorTuple = [number, number, number];

// Definition of an HSL color with named fields.
interface HSL {
  readonly h: number;
  readonly s: number;
  readonly l: number;
}

// Defines an interface to an immutable color object, which can be defined in
// any arbitrary format or color space and provides mapping to css strings,
// and functions to modify the color in various ways, returning a new color
// object rather than editing the current object in-place.
// Because these objects are immutable, it's expected that the methods such as
// cssString are efficient, as they can be computed at creation time, so they
// may be used in the hot path (render loop).
export interface Color {
  readonly cssString: string;
  readonly isLight: boolean;

  lighten(amount: number, max?: number): Color;
  darken(amount: number, min?: number): Color;
  saturate(amount: number, max?: number): Color;
  desaturate(amount: number, min?: number): Color;
  edit(hsl: Partial<HSL>): Color;
}

// Common base class for the two HSL* implementations.
// Avoids code duplication.
abstract class HSLColorBase {
  readonly raw: ColorTuple;

  constructor(values: ColorTuple|HSL) {
    if (Array.isArray(values)) {
      this.raw = values;
    } else {
      this.raw = [values.h, values.s, values.l];
    }
  }

  protected changeLightness(
      amount: number, min = LIGHTNESS_MIN, max = LIGHTNESS_MAX): ColorTuple {
    const [h, s, l] = this.raw;
    const newLightness = clamp(l + amount, min, max);
    return [h, s, newLightness];
  }

  protected changeSaturation(
      amount: number, min = LIGHTNESS_MIN, max = LIGHTNESS_MAX): ColorTuple {
    const [h, s, l] = this.raw;
    const newSaturation = clamp(s + amount, min, max);
    return [h, newSaturation, l];
  }
}

// Describes a color defined in HSLuv color space.
// See: https://www.hsluv.org/
export class HSLuvColor extends HSLColorBase implements Color {
  readonly cssString: string;
  readonly isLight: boolean;

  constructor(values: ColorTuple|HSL, alpha?: number) {
    super(values);

    this.cssString = hsluvToHex(this.raw);

    const [r1, g1, b1] = hsluvToRgb(this.raw);
    const r = r1 * 255;
    const g = g1 * 255;
    const b = b1 * 255;

    this.isLight = isLight(r, g, b);

    if (alpha === undefined) {
      this.cssString = `rgb(${r},${g},${b})`;
    } else {
      this.cssString = `rgba(${r},${g},${b},${alpha})`;
    }
  }

  lighten(amount: number, max = LIGHTNESS_MAX): HSLuvColor {
    return new HSLuvColor(this.changeLightness(amount, LIGHTNESS_MIN, max));
  }

  darken(amount: number, min = LIGHTNESS_MIN): HSLuvColor {
    return new HSLuvColor(this.changeLightness(-amount, min, LIGHTNESS_MAX));
  }

  saturate(amount: number, max = SATURATION_MAX): HSLuvColor {
    return new HSLuvColor(this.changeSaturation(amount, SATURATION_MIN, max));
  }

  desaturate(amount: number, min = SATURATION_MIN): HSLuvColor {
    return new HSLuvColor(this.changeSaturation(-amount, min, SATURATION_MAX));
  }

  edit(hsl: Partial<HSL>): HSLuvColor {
    const [h, s, l] = this.raw;
    return new HSLuvColor({h, s, l, ...hsl});
  }
}

// Describes a color defined in standard HSL format.
export class HSLColor extends HSLColorBase implements Color {
  readonly cssString: string;
  readonly isLight: boolean;

  constructor(values: ColorTuple|HSL, alpha?: number) {
    super(values);

    const [h, s, l] = this.raw;

    if (alpha === undefined) {
      this.cssString = `hsl(${h},${s}%,${l}%)`;
    } else {
      this.cssString = `hsl(${h},${s}%,${l}%,${alpha})`;
    }

    const [r, g, b] = hslToRGB(...this.raw);
    this.isLight = isLight(r, g, b);
  }

  lighten(amount: number, max = LIGHTNESS_MAX): HSLColor {
    return new HSLColor(this.changeLightness(amount, LIGHTNESS_MIN, max));
  }

  darken(amount: number, min = LIGHTNESS_MIN): HSLColor {
    return new HSLColor(this.changeLightness(-amount, min, LIGHTNESS_MAX));
  }

  saturate(amount: number, max = SATURATION_MAX): HSLColor {
    return new HSLColor(this.changeSaturation(amount, SATURATION_MIN, max));
  }

  desaturate(amount: number, min = SATURATION_MIN): HSLColor {
    return new HSLColor(this.changeSaturation(-amount, min, SATURATION_MAX));
  }

  edit(hsl: Partial<HSL>): HSLColor {
    const [h, s, l] = this.raw;
    return new HSLColor({h, s, l, ...hsl});
  }
}

export function hslToRGB(h: number, s: number, l: number): ColorTuple {
  h = h;
  s = s / SATURATION_MAX;
  l = l / LIGHTNESS_MAX;

  const c = (1 - Math.abs(2 * l - 1)) * s;
  const x = c * (1 - Math.abs((h / 60) % 2 - 1));
  const m = l - c / 2;

  let [r, g, b] = [0, 0, 0];

  if (0 <= h && h < 60) {
    [r, g, b] = [c, x, 0];
  } else if (60 <= h && h < 120) {
    [r, g, b] = [x, c, 0];
  } else if (120 <= h && h < 180) {
    [r, g, b] = [0, c, x];
  } else if (180 <= h && h < 240) {
    [r, g, b] = [0, x, c];
  } else if (240 <= h && h < 300) {
    [r, g, b] = [x, 0, c];
  } else if (300 <= h && h < 360) {
    [r, g, b] = [c, 0, x];
  }

  // Convert to 0-255 range
  r = Math.round((r + m) * 255);
  g = Math.round((g + m) * 255);
  b = Math.round((b + m) * 255);

  return [r, g, b];
}

// Get whether a color should be considered "light" based on its perceived
// brightness.
function isLight(r: number, g: number, b: number): boolean {
  // YIQ calculation from https://24ways.org/2010/calculating-color-contrast
  const yiq = ((r * 299) + (g * 587) + (b * 114)) / 1000;
  return (yiq >= 128);
}

// Comparison function used for sorting by color.
export function colorCompare(a: Color, b: Color): number {
  return a.cssString.localeCompare(b.cssString);
}
