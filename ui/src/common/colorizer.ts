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

export interface Color {
  h: number;
  s: number;
  l: number;
  a?: number;
}

const MD_PALETTE: Color[] = [
  {h: 4, s: 90, l: 58},     // 'red',
  {h: 340, s: 82, l: 52},   // 'pink',
  {h: 291, s: 64, l: 42},   // 'purple',
  {h: 262, s: 52, l: 47},   // 'deep purple'
  {h: 231, s: 48, l: 48},   // 'indigo',
  {h: 207, s: 90, l: 54},   // 'blue',
  {h: 199, s: 98, l: 48},   // 'light blue'
  {h: 187, s: 100, l: 42},  // 'cyan',
  {h: 174, s: 100, l: 29},  // 'teal',
  {h: 122, s: 39, l: 49},   // 'green',
  {h: 88, s: 50, l: 53},    // 'light green'
  {h: 66, s: 70, l: 54},    // 'lime',
  {h: 45, s: 100, l: 51},   // 'amber',
  {h: 36, s: 100, l: 50},   // 'orange',
  {h: 14, s: 100, l: 57},   // 'deep orange'
  {h: 16, s: 25, l: 38},    // 'brown',
  {h: 200, s: 18, l: 46},   // 'blue gray'
  {h: 54, s: 100, l: 62},   // 'yellow',
];

const GREY_COLOR: Color = {
  h: 0,
  s: 0,
  l: 62
};

function hash(s: string, max: number): number {
  let hash = 0x811c9dc5 & 0xfffffff;
  for (let i = 0; i < s.length; i++) {
    hash ^= s.charCodeAt(i);
    hash = (hash * 16777619) & 0xffffffff;
  }
  return Math.abs(hash) % max;
}

export function hueForCpu(cpu: number): number {
  return (128 + (32 * cpu)) % 256;
}

export const DESAT_RED: Color = {
  h: 3,
  s: 30,
  l: 49
};
export const DARK_GREEN: Color = {
  h: 120,
  s: 44,
  l: 34
};
export const LIME_GREEN: Color = {
  h: 75,
  s: 55,
  l: 47
};
export const TRANSPARENT_WHITE: Color = {
  h: 0,
  s: 1,
  l: 97,
  a: 0.55,
};
export const ORANGE: Color = {
  h: 36,
  s: 100,
  l: 50
};
export const INDIGO: Color = {
  h: 231,
  s: 48,
  l: 48
};
export const GREEN_500: Color = {
  h: 122,
  s: 39,
  l: 49
};
export const BLUE_500: Color = {
  h: 199,
  s: 98,
  l: 48
};
export const YELLOW_500: Color = {
  h: 54,
  s: 100,
  l: 62
};
export const RED_500: Color = {
  h: 14,
  s: 100,
  l: 57
};
export const LIGHT_GREEN_500: Color = {
  h: 76,
  s: 48,
  l: 68
};
export const PINK_500: Color = {
  h: 306,
  s: 92,
  l: 52
};
export const GRAY_500: Color = {
  h: 0,
  s: 0,
  l: 62
};


export function colorForState(state: string): Readonly<Color> {
  if (state === 'Running') {
    return DARK_GREEN;
  } else if (state.startsWith('Runnable')) {
    return LIME_GREEN;
  } else if (state.includes('Uninterruptible Sleep')) {
    if (state.includes('non-IO')) {
      return DESAT_RED;
    }
    return ORANGE;
  } else if (state.includes('Sleeping')) {
    return TRANSPARENT_WHITE;
  }
  return INDIGO;
}

export function textColorForState(stateCode: string): string {
  const background = colorForState(stateCode);
  return background.l > 80 ? '#404040' : '#fff';
}

export function colorForTid(tid: number): Color {
  const colorIdx = hash(tid.toString(), MD_PALETTE.length);
  return Object.assign({}, MD_PALETTE[colorIdx]);
}

export function colorForThread(thread?: {pid?: number, tid: number}): Color {
  if (thread === undefined) {
    return Object.assign({}, GREY_COLOR);
  }
  const tid = thread.pid ? thread.pid : thread.tid;
  return colorForTid(tid);
}

// 40 different random hues 9 degrees apart.
export function randomColor(): string {
  const hue = Math.floor(Math.random() * 40) * 9;
  return '#' + hsl.hex([hue, 90, 30]);
}

// Chooses a color uniform at random based on hash(sliceName).  Returns [hue,
// saturation, lightness].
//
// Prefer converting this to an RGB color using hsluv, not the browser's
// built-in vanilla HSL handling.  This is because this function chooses
// hue/lightness uniform at random, but HSL is not perceptually uniform.  See
// https://www.boronine.com/2012/03/26/Color-Spaces-for-Human-Beings/.
//
// If isSelected, the color will be particularly dark, making it stand out.
export function hslForSlice(
    sliceName: string, isSelected: boolean|null): [number, number, number] {
  const hue = hash(sliceName, 360);
  // Saturation 100 would give the most differentiation between colors, but it's
  // garish.
  const saturation = 80;
  const lightness = isSelected ? 30 : hash(sliceName + 'x', 40) + 40;
  return [hue, saturation, lightness];
}

// Lightens the color for thread slices to represent wall time.
export function hslForThreadIdleSlice(
    hue: number,
    saturation: number,
    lightness: number,
    isSelected: boolean|null): [number, number, number] {
  // Increase lightness by 80% when selected and 40% otherwise,
  // without exceeding 88.
  let newLightness = isSelected ? lightness * 1.8 : lightness * 1.4;
  newLightness = Math.min(newLightness, 88);
  return [hue, saturation, newLightness];
}

export function colorToStr(color: Color) {
  if (color.a !== undefined) {
    return `hsla(${color.h}, ${color.s}%, ${color.l}%, ${color.a})`;
  }
  return `hsl(${color.h}, ${color.s}%, ${color.l}%)`;
}

export function colorCompare(x: Color, y: Color) {
  return (x.h - y.h) || (x.s - y.s) || (x.l - y.l);
}
