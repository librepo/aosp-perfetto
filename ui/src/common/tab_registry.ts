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
  tabDesc?: TabDescriptor;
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
  private _openTabsState: string[] = [];
  private _openTabs: ResolvedTab[] = [];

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
    this.update();
    return this._openTabs;
  }

  /**
   * Updates the list of resolved tabs.
   */
  update() {
    const state = this._store.state;
    if (state.openTabs === this._openTabsState) {
      // Nothing to do
      return;
    }

    // Update the list of resolved tabs
    const newTabs = state.openTabs.map((uri) => {
      return {
        uri,
        tabDesc: this._registry.get(uri),
      };
    });

    // Call onShow() on all tabs which have been added since the previous
    // update cycle
    for (const newTab of newTabs) {
      if (newTab.tabDesc) {
        const oldTab = this._openTabs.find((tab) => tab?.uri === newTab.uri);
        if (!oldTab) {
          console.debug(`Calling onShow() on ${newTab.uri}`);
          newTab.tabDesc?.onShow?.();
        }
      }
    }

    // Call onHide() on all tabs which have been removed since the previous
    // update cycle
    for (const oldTab of this._openTabs) {
      const foundTab = newTabs.find((tab) => tab?.uri === oldTab.uri);
      if (!foundTab) {
        // Attempt to call onHide
        console.debug(`Calling onHide() on ${oldTab.uri}`);
        oldTab.tabDesc?.onHide?.();

        // If ephemeral, also unregister the tab
        if (oldTab.tabDesc?.isEphemeral) {
          console.debug(`Un-registering ephemeral tab ${oldTab.uri}`);
          this._registry.delete(oldTab.uri);
        }
      }
    }

    this._openTabs = newTabs;
    this._openTabsState = state.openTabs;
  }
}
