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

// A keyboard layout map that converts keyboard event codes (e.g. 'KeyX') to
// their equivalent glyphs for a given keyboard layout (e.g. 'x').
export interface KeyboardLayoutMap {
  get(code: string): string|undefined;
}

// A fallback keyboard map based on the QWERTY keymap. Converts keyboard event
// codes to their associated glyphs on a QWERTY keyboard.
class QuertyKeyboardMap implements KeyboardLayoutMap {
  get(code: string): string {
    // Converts 'KeyX' -> 'x'
    return code.replace(/^Key([A-Z])$/, '$1').toLowerCase();
  }
}

// Fetch the user's current keyboard layout map
export async function getKeyboardLayoutMap(): Promise<KeyboardLayoutMap> {
  // navigator.keyboard is an experimental feature that is not supported on many
  // browsers, and since typescript knows nothing of it we need to relax types.
  if ('keyboard' in navigator) {
    // Assume navigator has a 'keyboard' field, seeing as we just checked this
    const nav = navigator as Navigator & Record<'keyboard', any>;
    return await nav.keyboard.getLayoutMap();
  } else {
    // If the browser doesn't support this feature, fall back to a QWERTY map
    return new QuertyKeyboardMap();
  }
}
