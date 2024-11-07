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

// Indicates the potential enabled states the sidebar can be in.
export type SidebarEnabled = 'ENABLED' | 'DISABLED';

// Indicates the potential visibility states the sidebar can be in.
export type SidebarVisibility = 'HIDDEN' | 'VISIBLE';

export interface SidebarSection {
  readonly id: string;
  readonly title: string;
  readonly summary: string;
}

export const SIDEBAR_SECTIONS: SidebarSection[] = [
  {
    id: 'navigation',
    title: 'Navigation',
    summary: 'Open or record a new trace',
  },
  {
    id: 'current_trace',
    title: 'Current Trace',
    summary: 'Actions on the current trace',
  },
  {
    id: 'convert_trace',
    title: 'Convert Trace',
    summary: 'Convert to other formats',
  },
  {
    id: 'example_traces',
    title: 'Example Traces',
    summary: 'Open an example trace',
  },
  {
    id: 'support',
    title: 'Support',
    summary: 'Documentation & Bugs',
  },
] as const;

export type SidebarSectionIds = (typeof SIDEBAR_SECTIONS)[number]['id'];

export interface SidebarManager {
  readonly sidebarEnabled: SidebarEnabled;

  /**
   * Adds a new menu item to the sidebar.
   * All entries must map to a command. This will allow the shortcut and
   * optional shortcut to be displayed on the UI.
   */
  addMenuItem(menuItem: SidebarMenuItem): void;

  /**
   * Gets the current visibility of the sidebar.
   */
  get sidebarVisibility(): SidebarVisibility;

  /**
   * Toggles the visibility of the sidebar. Can only be called when
   * `sidebarEnabled` returns `ENABLED`.
   */
  toggleSidebarVisbility(): void;
}

export type SidebarMenuItem = {
  readonly title: string;
  readonly section: SidebarSectionIds;
  readonly icon?: string;
  readonly cssClass?: string;
  readonly tooltip?: string;
  readonly priority?: number;

  // Optionally the user can pass a function that will be invoked on every
  // render cycle. If the function returns a string, the item will be treated
  // as disabled and the returned string will used to communicate in a popup
  // why the item was disabled.
  readonly isDisabled?: () => string /* disabled reason */ | undefined;
} & ExactlyOne<{
  // The ID of the command that will be invoked when clicking.
  readonly commandId: string;

  // The URL to navigate to. It can be either:
  // - A local route (e.g. ''#!/query').
  // - An absolute URL (e.g. 'https://example.com'). In this case the link will
  //   be open in a target=_blank new tag.
  readonly href: string;

  // The function that will be invoked when clicking. If the function returns
  // a promise, a spinner will be drawn next to the sidebar entry until the
  // promise resolves.
  readonly action: () => unknown | Promise<unknown>;
}>;
