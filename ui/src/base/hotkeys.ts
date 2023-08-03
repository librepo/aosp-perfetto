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

import {elementIsEditable} from './dom_utils';


type Alphabet = 'A'|'B'|'C'|'D'|'E'|'F'|'G'|'H'|'I'|'J'|'K'|'L'|'M'|'N'|'O'|'P'|
    'Q'|'R'|'S'|'T'|'U'|'V'|'W'|'X'|'Y'|'Z';
type Numbers = '0'|'1'|'2'|'3'|'4'|'5'|'6'|'7'|'8'|'9';
type Special = 'Enter'|'Escape'|'/'|'?'|'!'|'Space'|'ArrowUp'|'ArrowDown';
// Add more modifiers here
export type Modifier = ''|'Mod+'|'Shift+'|'Ctrl+'|'Alt+'|'Mod+Shift+';
export type Key = Alphabet|Numbers|Special;
export type Hotkey = `${'!'|''}${Modifier}${Key}`;

// Represents a deconstructed hotkey.
export interface HotkeyParts {
  // The name of the primary key for this key combo.
  key: Key;

  // All the modifier keys as one big chunk. E.g. 'Mod+Shift+'.
  modifier: Modifier;

  // Whether this hotkey should register when the event target is inside an
  // editable field.
  // For exmaple, single key hotkeys like "A" should probably not work inside
  // editable fields, but something like "Mod+A" probably should.
  allowInEditable: boolean;
}

// Deconstruct a hotkey from its string representation into its constituent
// parts.
export function parseHotkey(hotkey: Hotkey): HotkeyParts|null {
  const regex = /^(!?)((Mod\+|Shift\+|Alt\+|Ctrl\+)*)(.*)$/;
  const result = hotkey.match(regex);

  if (!result) {
    return null;
  }

  return {
    key: result[result.length - 1] as Key,
    modifier: result[2] as Modifier,
    allowInEditable: result[1] === '!',
  };
}

// Like |KeyboardEvent| but all feilds apart from |key| are optional.
export type KeyboardEventLike =
    Pick<KeyboardEvent, 'key'>&Partial<KeyboardEvent>;

// Check whether |hotkey| is present in the keyboard event |event|.
export function checkHotkey(
    hotkey: Hotkey, event: KeyboardEventLike, spoofPlatform?: Platform):
    boolean {
  const result = parseHotkey(hotkey);
  if (!result) {
    return false;
  }

  const {key, allowInEditable} = result;
  const {target = null} = event;

  const inEditable = elementIsEditable(target);
  if (inEditable && !allowInEditable) {
    return false;
  }
  return compareKeys(event, key) && checkMods(event, hotkey, spoofPlatform);
}

// Return true if |key| matches the event's key.
function compareKeys(e: KeyboardEventLike, key: Key): boolean {
  return e.key.toLowerCase() === key.toLowerCase();
}

// Return true if modifiers specified in |mods| match those in the event.
function checkMods(
    event: KeyboardEventLike, hotkey: Hotkey, spoofPlatform?: Platform):
    boolean {
  const platform = spoofPlatform ?? getPlatform();

  const {
    ctrlKey = false,
    altKey = false,
    shiftKey = false,
    metaKey = false,
  } = event;

  const wantShift = hotkey.includes('Shift');
  const wantAlt = hotkey.includes('Alt');
  const wantCtrl = platform === 'Mac' ?
      hotkey.includes('Ctrl') :
      (hotkey.includes('Ctrl') || hotkey.includes('Mod'));
  const wantMeta = platform === 'Mac' && hotkey.includes('Mod');

  return metaKey === wantMeta && shiftKey === wantShift && altKey === wantAlt &&
      ctrlKey === wantCtrl;
}

export type Platform = 'Mac'|'PC';

// Get the current platform (PC or Mac).
export function getPlatform(spoof?: Platform): Platform {
  if (spoof) {
    return spoof;
  } else {
    return window.navigator.platform.indexOf('Mac') !== -1 ? 'Mac' : 'PC';
  }
}
