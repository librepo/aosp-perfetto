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

import m from 'mithril';

import {Gate} from '../base/mithril_utils';
import {exists} from '../base/utils';
import {Actions} from '../common/actions';
import {pluginManager} from '../common/plugins';
import {EmptyState} from '../widgets/empty_state';

import {
  DragHandle,
  getDetailsHeight,
  Tab,
  TabDropdownEntry,
} from './drag_handle';
import {globals} from './globals';

interface TabWithContent extends Tab {
  content: m.Children;
}

export class DetailsPanelV2 implements m.ClassComponent {
  private detailsHeight = getDetailsHeight();

  view() {
    const tabs = globals.state.tabs.openTabs.map((uri): TabWithContent => {
      const tabDesc = pluginManager.resolveTab(uri);
      if (exists(tabDesc)) {
        return {
          key: uri,
          hasCloseButton: true,
          title: tabDesc.content.getTitle(),
          content: tabDesc.content.render(),
        };
      } else {
        return {
          key: uri,
          hasCloseButton: true,
          title: 'Tab does not exist',
          content: undefined,
        };
      }
    });

    // Add the permanent current selection tab to the front of the list of tabs
    tabs.unshift({
      key: 'current_selection',
      title: 'Current Selection',
      content: this.renderCurrentSelectionTabContent(),
    });

    const tabDropdownEntries =
        pluginManager.tabs()
            .filter(([_, tab]) => tab.isEphemeral === false)
            .map(([uri, tab]): TabDropdownEntry => {
              return {
                key: uri,
                title: tab.content.getTitle(),
                onClick: () => globals.dispatch(Actions.openTab({uri})),
              };
            });

    return [
      m(DragHandle, {
        resize: (height: number) => {
          this.detailsHeight = Math.max(height, 0);
        },
        height: this.detailsHeight,
        tabs,
        currentTabKey: globals.state.tabs.currentTab,
        tabDropdownEntries,
        onTabClick: (key) => globals.dispatch(Actions.openTab({uri: key})),
        onTabClose: (key) => globals.dispatch(Actions.closeTab({uri: key})),
      }),
      m(
          '.details-panel-container',
          {
            style: {height: `${this.detailsHeight}px`},
          },
          tabs.map(({key, content}) => {
            const active = key === globals.state.tabs.currentTab;
            return m(Gate, {open: active}, content);
          }),
          ),
    ];
  }

  private renderCurrentSelectionTabContent(): m.Children {
    const cs = globals.state.currentSelection;
    if (!exists(cs)) {
      return m(EmptyState, {
        className: 'pf-noselection',
        header: 'No selection',
        detail: 'Please select something',
      });
    }
    const panels = pluginManager.detailsPanels().map((dp) => dp.render(cs));
    // First first truthy panel
    const panel = panels.find((panel) => panel);

    if (!Boolean(panel)) {
      return m(EmptyState, {
        className: 'pf-noselection',
        header: 'No details available',
        detail: `Selection kind: '${cs.kind}'`,
        icon: 'warning',
      });
    }
    return panel;
  }
}
