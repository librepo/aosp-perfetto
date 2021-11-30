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

// import * as convert from 'color-convert';
import {hsluvToHex, hsluvToRgb} from 'hsluv';

// There are three important interfaces for users:
// - Color, an immutable representation of a single color.
// - Palette, a set of colors used t o represent data
// - Colorizer, something that can map the user level concepts of
//   the UI (slice name, tid, pid, process name, CPU, etc) on to
//   a color from a palette.
// These are defined below:

export interface Color {
  readonly r: number;    // Red a number between 0 and 1
  readonly b: number;    // Blue, a number between 0 and 1
  readonly g: number;    // Green, a number between 0 and 1
  readonly h: number;    // Hue a number between 0 and 360
  readonly s: number;    // Saturation, a number between 0 and 100
  readonly l: number;    // Lightness, a number between 0 and 100
  readonly rgb: string;  // String in the format: 'rgb(42, 43, 44)'
  readonly hex: string;  // String in the format: #99aabb

  readonly lighter: Color;
  readonly darker: Color;
  readonly grayscale: Color;
  readonly muted: Color;
}

export interface Palette {
  // Useful access to a handful of common colors:
  readonly white: Color;
  readonly black: Color;
  getColor(n: number): Color;
}

export interface Colorizer {
  setCpu(cpu: number): void;
  setPid(pid: number): void;
  setTid(tid: number): void;
  clear(): void;
  getColor(): Color;
}

// Principles:
// - No string formatting/math at runtime. We should precompute every
//   representation of every color we might need.
// - We have three separate concerns:
//   1. Computing/defining a palette of colors which will be used to convey
//      information.
//   2. Assigning a given slice/counter/icon/etc to a color in the palette
//      based on one or more attributes (name, pid, tid, ...).
//   3. For a given color providing related colors for the various
//      possible semantic states (selected, highlighted, not-selected, etc)
//   These should be handled separately.

// You could define MutableColor in terms of Color with sufficient type magic
// but it's clearer just to duplicate.
interface MutableColor {
  r?: number;    // Red a number between 0 and 1
  b?: number;    // Blue, a number between 0 and 1
  g?: number;    // Green, a number between 0 and 1
  h?: number;    // Hue a number between 0 and 360
  s?: number;    // Saturation, a number between 0 and 100
  l?: number;    // Lightness, a number between 0 and 100
  rgb?: string;  // String in the format: 'rgb(42, 43, 44)'
  hex?: string;  // String in the format: #99aabb

  lighter?: MutableColor;
  darker?: MutableColor;
  grayscale?: MutableColor;
  muted?: MutableColor;
}


function isColor(c: MutableColor): c is Color {
  const seen = new Set();
  function isColorHelper(c: MutableColor|undefined): c is Color {
    if (c === undefined) {
      return false;
    }
    if (seen.has(c)) {
      return true;
    }
    seen.add(c);

    if (c.h === undefined) return false;
    if (c.s === undefined) return false;
    if (c.l === undefined) return false;
    if (c.r === undefined) return false;
    if (c.b === undefined) return false;
    if (c.g === undefined) return false;
    if (c.rgb === undefined) return false;
    if (c.hex === undefined) return false;

    if (!isColorHelper(c.lighter)) {
      return false;
    }
    if (!isColorHelper(c.darker)) {
      return false;
    }
    if (!isColorHelper(c.grayscale)) {
      return false;
    }
    if (!isColorHelper(c.muted)) {
      return false;
    }
    return true;
  }
  return isColorHelper(c);
}

export interface Hsl {
  h: number;  // hue, number between 0 and 360
  s: number;  // saturation, number between 0 and 100
  l: number;  // lightness, number between 0 and 100
}

// Starting with the color |hsl| generate |n| colors equally spaced colors
// with different hues.
export function hues(n: number, hsl: Hsl): Hsl[] {
  const result = [];
  for (let i = 0; i < n; ++i) {
    result.push({
      h: hsl.h + (360 / n) * i,
      s: hsl.s,
      l: hsl.l,
    });
  }
  return result;
}

// Returns strings in the format 'rgb(255, 42, 0)'
function rgbToString(r: number, g: number, b: number): string {
  const rs = Math.round(r * 255);
  const gs = Math.round(g * 255);
  const bs = Math.round(b * 255);
  return `rgb(${rs}, ${gs}, ${bs})`;
}

function lighten({h, s, l}: Hsl): Hsl {
  return {
    h,
    s,
    l: Math.min(l + 10, 100),
  };
}

function darken({h, s, l}: Hsl): Hsl {
  return {
    h,
    s,
    l: Math.max(l - 10, 0),
  };
}

function muted({h, s, l}: Hsl): Hsl {
  return {
    h,
    s: Math.max(s - 10, 0),
    l: Math.min(l + 20, 100),
  };
}

function grayed({h, l}: Hsl): Hsl {
  return {
    h,
    s: 0,
    l,
  };
}

class ColorBuilder {
  private readonly cache: Map<string, MutableColor>;

  constructor() {
    this.cache = new Map();
  }

  buildColor(hsl: Hsl): Color {
    const {h, s, l} = hsl;
    const hex = hsluvToHex([h, s, l]);
    const maybeColor = this.cache.get(hex);
    if (maybeColor !== undefined && isColor(maybeColor)) {
      return maybeColor;
    }

    const [r, g, b] = hsluvToRgb([h, s, l]);
    const c: MutableColor = {
      h,
      s,
      l,
      r,
      b,
      g,
      rgb: rgbToString(r, g, b),
      hex,
    };
    this.cache.set(hex, c);

    c.lighter = c;
    c.darker = c;
    c.muted = c;
    c.grayscale = c;

    c.lighter = this.buildColor(lighten(hsl));
    c.darker = this.buildColor(darken(hsl));
    c.grayscale = this.buildColor(grayed(hsl));
    c.muted = this.buildColor(muted(hsl));

    if (!isColor(c)) {
      console.log(c);
      throw new Error(`Bad color! ${c.hex}`);
    }
    return c;
  }

  buildColors(hsls: Hsl[]): Color[] {
    return hsls.map(this.buildColor.bind(this));
  }
}

export class StaticPalette implements Palette {
  private readonly palette: Color[];
  private readonly paletteSize: number;
  readonly black: Color;
  readonly white: Color;

  constructor(hsls: Hsl[]) {
    const builder = new ColorBuilder();
    this.palette = builder.buildColors(hsls);
    this.paletteSize = this.palette.length;
    this.black = builder.buildColor({h: 0, s: 0, l: 0});
    this.white = builder.buildColor({h: 0, s: 0, l: 100});
  }

  getColor(n: number): Color {
    return this.palette[n % this.paletteSize];
  }
}

class Hasher {
  private state: number;

  constructor() {
    this.state = 0;
    this.reset();
  }

  reset() {
    this.state = 0x811c9dc5 & 0xfffffff;
  }

  updateString(s: string): void {
    for (let i = 0; i < s.length; i++) {
      this.state ^= s.charCodeAt(i);
      this.state = (this.state * 16777619) & 0xffffffff;
    }
  }

  updateNumber(n: number) {
    this.updateString(n.toString());
  }

  digest(): number {
    return Math.abs(this.state);
  }
}

export class HashEverythingColorizer implements Colorizer {
  readonly palette: Palette;
  private readonly hasher: Hasher;
  private cpu?: number;
  private pid?: number;
  private tid?: number;

  constructor(palette: Palette) {
    this.palette = palette;
    this.hasher = new Hasher();
  }

  getColor(): Color {
    this.hasher.reset();
    if (this.cpu !== undefined) {
      this.hasher.updateNumber(this.cpu);
    }
    if (this.pid !== undefined) {
      this.hasher.updateNumber(this.pid);
    }
    if (this.tid !== undefined) {
      this.hasher.updateNumber(this.tid);
    }
    return this.palette.getColor(this.hasher.digest());
  }

  setCpu(cpu: number) {
    this.cpu = cpu;
  }

  setPid(pid: number) {
    this.pid = pid;
  }

  setTid(tid: number) {
    this.tid = tid;
  }

  clear() {
    this.cpu = undefined;
    this.pid = undefined;
    this.tid = undefined;
  }
}

export const palette30 = new StaticPalette(hues(30, {
  h: 0,
  s: 80,
  l: 40,
}));
