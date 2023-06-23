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

// This code can be used in unittests where we can't read CSS variables.
// Also we cannot have global constructors beacause when the javascript is
// loaded, the CSS might not be ready yet.
export let TRACK_SHELL_WIDTH = 100;
export let SIDEBAR_WIDTH = 100;
export let TOPBAR_HEIGHT = 48;
export let SELECTION_STROKE_COLOR = '#00344596';
export let SELECTION_FILL_COLOR = '#8398e64d';
export let OVERVIEW_TIMELINE_NON_VISIBLE_COLOR = '#c8c8c8cc';
export let DEFAULT_DETAILS_CONTENT_HEIGHT = 280;
export const SELECTED_LOG_ROWS_COLOR = '#D2EFE0';

export let MAIN_BACKGROUND_COLOR ='#ffffff'; // #ffffff
export let ALT_BACKGROUND_COLOR ='#eff2f5';
export let EXPANDED_BACKGROUND_COLOR ='#262f3b';
export let HOVER_BACKGROUND_COLOR ='#4966a2';
export let INPUT_BACKGROUND_COLOR ='#3d5688';
export let OVERVIEW_BACKGROUND_COLOR = '#fffffff';
export let MAIN_FOREGROUND_COLOR ='#3c4b5d';
export let ALT_FOREGROUND_COLOR ='#121212';
export let ACCENT_COLOR ='#c7d0db';
export let ACTIVE_COLOR ='#243e71';
export let BORDER_COLOR ='#dadada';
export let ALT_BORDER_COLOR ='#999';
export let CPU_IDLE_COLOR = '#f0f0f0';

export function initCssConstants() {
  TRACK_SHELL_WIDTH = getCssNum('--track-shell-width') || TRACK_SHELL_WIDTH;
  SIDEBAR_WIDTH = getCssNum('--sidebar-width') || SIDEBAR_WIDTH;
  TOPBAR_HEIGHT = getCssNum('--topbar-height') || TOPBAR_HEIGHT;
  SELECTION_STROKE_COLOR =
      getCssStr('--selection-stroke-color') || SELECTION_STROKE_COLOR;
  SELECTION_FILL_COLOR =
      getCssStr('--selection-fill-color') || SELECTION_FILL_COLOR;
  OVERVIEW_TIMELINE_NON_VISIBLE_COLOR =
      getCssStr('--overview-timeline-non-visible-color') ||
      OVERVIEW_TIMELINE_NON_VISIBLE_COLOR;
  DEFAULT_DETAILS_CONTENT_HEIGHT =
      getCssNum('--details-content-height') || DEFAULT_DETAILS_CONTENT_HEIGHT;

  MAIN_BACKGROUND_COLOR = getCssStr('--main-background-color') || MAIN_BACKGROUND_COLOR;
  ALT_BACKGROUND_COLOR = getCssStr('--alt-background-color') || ALT_BACKGROUND_COLOR;
  EXPANDED_BACKGROUND_COLOR = getCssStr('--expanded-background-color') || EXPANDED_BACKGROUND_COLOR;
  HOVER_BACKGROUND_COLOR = getCssStr('--hover-background-color') || HOVER_BACKGROUND_COLOR;
  INPUT_BACKGROUND_COLOR = getCssStr('--input-background-color') || INPUT_BACKGROUND_COLOR;
  OVERVIEW_BACKGROUND_COLOR = getCssStr('--overview-background-color') || OVERVIEW_BACKGROUND_COLOR;
  MAIN_FOREGROUND_COLOR = getCssStr('--main-foreground-color') || MAIN_FOREGROUND_COLOR;
  ALT_FOREGROUND_COLOR = getCssStr('--alt-foreground-color') || ALT_FOREGROUND_COLOR;
  ACCENT_COLOR = getCssStr('--accent-color') || ACCENT_COLOR;
  ACTIVE_COLOR = getCssStr('--active-color') || ACTIVE_COLOR;
  BORDER_COLOR = getCssStr('--border-color') || BORDER_COLOR;
  ALT_BORDER_COLOR = getCssStr('--alt-border-color') || ALT_BORDER_COLOR;
  CPU_IDLE_COLOR = getCssStr('--cpu-idle-color') || CPU_IDLE_COLOR;
}

export function getCssStr(prop: string): string {
  if (typeof window === 'undefined') return '';
  const doc = window.document.documentElement;
  return window.getComputedStyle(doc).getPropertyValue(prop).trim();
}

export function setCssStr(prop: string, value: string): void {
  window.document.documentElement.style.setProperty(prop, value);
}

function getCssNum(prop: string): number|undefined {
  const str = getCssStr(prop);
  if (str === undefined) return undefined;
  const match = str.match(/^\W*(\d+)px(|\!important')$/);
  if (!match) throw Error(`Could not parse CSS property "${str}" as a number`);
  return Number(match[1]);
}
