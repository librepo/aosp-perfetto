// Copyright (C) 2024 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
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
import {Disposable, Trash} from '../base/disposable';
import {AggregationPanel} from './aggregation_panel';
import {globals} from './globals';
import {isEmptyData} from '../common/aggregation_data';
import {DetailsShell} from '../widgets/details_shell';
import {Button, ButtonBar} from '../widgets/button';
import {raf} from '../core/raf_scheduler';
import {EmptyState} from '../widgets/empty_state';
import {FlowEventsAreaSelectedPanel} from './flow_events_panel';
import {PivotTable} from './pivot_table';

class AreaDetailsPanel implements m.ClassComponent {
  private currentTab: string|undefined = undefined;

  private getCurrentAggType(): string|undefined {
    const types = this.loadAreaViews()
      .map(({key}) => key);

    if (types.length === 0) {
      return undefined;
    }

    if (this.currentTab === undefined) {
      return types[0];
    }

    if (!types.includes(this.currentTab)) {
      return types[0];
    }

    return this.currentTab;
  }

  private loadAreaViews(): {key: string, name: string, content: m.Children}[] {
    const views = [];

    for (const [key, value] of globals.aggregateDataStore.entries()) {
      if (!isEmptyData(value)) {
        views.push({
          key: value.tabName,
          name: value.tabName,
          content: m(AggregationPanel, {kind: key, key, data: value}),
        });
      }
    }

    // Add this after all aggregation panels, to make it appear after 'Slices'
    if (globals.selectedFlows.length > 0) {
      views.push({
        key: 'selected_flows',
        name: 'Flow Events',
        content: m(FlowEventsAreaSelectedPanel),
      });
    }

    if (globals.state.nonSerializableState.pivotTable.selectionArea !==
      undefined) {
      views.push({
        key: 'pivot_table',
        name: 'Pivot Table',
        content: m(PivotTable, {
          selectionArea:
              globals.state.nonSerializableState.pivotTable.selectionArea,
        }),
      });
    }

    return views;
  }

  view(_: m.Vnode): m.Children {
    const views = this.loadAreaViews();

    const aggregationButtons = views
      .map(({key, name}) => {
        return m(Button,
          {
            onclick: () => {
              this.currentTab = key;
              raf.scheduleFullRedraw();
            },
            key,
            label: name,
            active: this.getCurrentAggType() === key,
            minimal: true,
          },
        );
      });

    const content = this.renderAggregationContent();

    if (content === undefined) {
      return this.renderEmptyState();
    }

    return m(DetailsShell,
      {
        title: 'Area',
        description: m(ButtonBar, aggregationButtons),
      },
      content,
    );
  }

  private renderAggregationContent(): m.Children {
    const views = this.loadAreaViews();
    const currentTab = this.getCurrentAggType();
    if (currentTab === undefined) return undefined;
    return views.find(({key}) => key === currentTab)?.content;
  }

  private renderEmptyState(): m.Children {
    return m(EmptyState, {
      className: 'pf-noselection',
      title: 'Unsupported area selection',
    },
    'No details available for this area selection');
  }
}

export class AggregationsTabs implements Disposable {
  private trash = new Trash();

  constructor() {
    const unregister = globals.tabManager.registerDetailsPanel({
      render(selection) {
        if (selection.kind === 'AREA') {
          return m(AreaDetailsPanel);
        } else {
          return undefined;
        }
      },
    });

    this.trash.add(unregister);
  }

  dispose(): void {
    this.trash.dispose();
  }
}
