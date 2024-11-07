// Copyright (C) 2024 The Android Open Source Project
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

import {ExactlyOne} from '../base/utils';

// For now sections are fixed and cannot be extended by plugins.
export const SIDEBAR_SECTIONS = {
  navigation: {
    title: 'Navigation',
    summary: 'Open or record a new trace',
  },
  current_trace: {
    title: 'Current trace',
    summary: 'Actions on the current trace',
  },
  convert_trace: {
    title: 'Convert trace',
    summary: 'Convert to other formats',
  },
  example_traces: {
    title: 'Example traces',
    summary: 'Open an example trace',
  },
  support: {
    title: 'Support',
    summary: 'Documentation & Bugs',
  },
} as const;

export type SidebarSections = keyof typeof SIDEBAR_SECTIONS;

export interface SidebarManager {
  readonly enabled: boolean;

  /**
   * Adds a new menu item to the sidebar.
   * All entries must map to a command. This will allow the shortcut and
   * optional shortcut to be displayed on the UI.
   */
  addMenuItem(menuItem: SidebarMenuItem): void;

  /**
   * Gets the current visibility of the sidebar.
   */
  get visible(): boolean;

  /**
   * Toggles the visibility of the sidebar. Can only be called when
   * `sidebarEnabled` returns `ENABLED`.
   */
  toggleVisibility(): void;
}

export type SidebarMenuItem = {
  readonly title: string;
  readonly section: SidebarSections;
  readonly icon?: string;
  readonly cssClass?: string;
  readonly tooltip?: string;
  readonly sortOrder?: number;

  /**
   * Optionally the user can pass a function that will be invoked on every
   * render cycle. If the function returns a string, the item will be treated
   * as disabled and the returned string will used to communicate in a popup
   * why the item was disabled.
   */
  readonly isDisabled?: () => string /* disabled reason */ | undefined;
} & ExactlyOne<{
  // One of the following arguments must be specified.

  /**
   * The URL to navigate to. It can be either:
   * - A local route (e.g. ''#!/query').
   * - An absolute URL (e.g. 'https://example.com'). In this case the link will
   *   be open in a target=_blank new tag.
   */
  readonly href: string;

  /**
   * The function that will be invoked when clicking. If the function returns
   * a promise, a spinner will be drawn next to the sidebar entry until the
   * promise resolves.
   */
  readonly action: () => unknown | Promise<unknown>;

  /** The ID of the command that will be invoked when clicking */
  readonly commandId: string;
}>;
