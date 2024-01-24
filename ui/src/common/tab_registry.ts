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

import {CurrentSelectionSection, Store, TabDescriptor} from '../public';

import {TabsV2State} from './state';

export interface ResolvedTab {
  uri: string;
  tab?: TabDescriptor;
}

/**
 * Maintains tab & current selection section registry, and keeps track of
 * resolved tracks ensuring lifecycle methods are called.
 */
export class TabManager {
  private _store: Store<TabsV2State>;

  constructor(store: Store<TabsV2State>) {
    this._store = store;
  }

  private _registry = new Map<string, TabDescriptor>();
  private _currentSelectionSectionReg = new Set<CurrentSelectionSection>();
  private _currentTabs = new Map<string, TabDescriptor>();

  registerTab(desc: TabDescriptor): void {
    this._registry.set(desc.uri, desc);
  }

  unregisterTab(uri: string): void {
    this._registry.delete(uri);
  }

  registerCurrentSelectionSection(section: CurrentSelectionSection): void {
    this._currentSelectionSectionReg.add(section);
  }

  unregisterCurrentSelectionSection(section: CurrentSelectionSection): void {
    this._currentSelectionSectionReg.delete(section);
  }

  resolveTab(uri: string): TabDescriptor|undefined {
    return this._registry.get(uri);
  }

  /**
   * Get the list of all registered tabs.
   */
  get tabs(): TabDescriptor[] {
    return Array.from(this._registry.values());
  }

  get currentSelectionSections(): CurrentSelectionSection[] {
    return Array.from(this._currentSelectionSectionReg);
  }

  /**
   * Updates and returns the list of open tabs as resolved TabDescriptor objects
   * based on this current list of tabs in the store.
   */
  get openTabs(): ResolvedTab[] {
    // Refresh the list of old tabs
    const newTabs = new Map<string, TabDescriptor>();
    const tabs: ResolvedTab[] = [];

    this._store.state.openTabs.forEach((uri) => {
      const newTab = this._registry.get(uri);
      tabs.push({uri, tab: newTab});

      if (newTab) {
        newTabs.set(uri, newTab);
      }
    });

    // If there are any tabs in newTabs that are not in currentTabs call onShow
    for (const [uri, tab] of newTabs) {
      const oldTab = this._currentTabs.get(uri);
      if (!oldTab) {
        console.debug(`Calling onShow() on ${tab.uri}`);
        tab.onShow?.();
      }
    }

    // If there are any tabs in currentTabs that are not in newTabs, call onhide
    for (const [uri, tab] of this._currentTabs) {
      const newTab = newTabs.get(uri);
      if (!newTab) {
        tab.onHide?.();

        // Attempt to call onHide
        console.debug(`Calling onHide() on ${tab.uri}`);
        tab.onHide?.();

        // If ephemeral, also unregister the tab
        if (tab.isEphemeral) {
          console.debug(`Un-registering ephemeral tab ${tab.uri}`);
          this._registry.delete(tab.uri);
        }
      }
    }

    this._currentTabs = newTabs;

    return tabs;
  }
}
