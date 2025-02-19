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

import m from 'mithril';
import SqlModulesPlugin from '../dev.perfetto.SqlModules';

import {PageWithTraceAttrs} from '../../public/page';
import {DataVisualiser} from './data_visualiser/data_visualiser';
import {QueryBuilder} from './query_builder/builder';
import {Button} from '../../widgets/button';
import {Intent} from '../../widgets/common';
import {QueryNode} from './query_node';
import {MenuItem} from '../../widgets/menu';
import {Icons} from '../../base/semantic_icons';
import {VisViewSource} from './data_visualiser/view_source';

export interface ExplorePageState {
  rootQueryNode?: QueryNode; // Root Query Node
  activeQueryNode?: QueryNode; // Selected Query Node on which to perform actions
  activeViewSource?: VisViewSource; // View Source of activeQueryNode
  selectedMode: ExplorePageModes;
}

export enum ExplorePageModes {
  QUERY_BUILDER,
  DATA_VISUALISER,
}

export const ExplorePageModeToLabel: Record<ExplorePageModes, string> = {
  [ExplorePageModes.QUERY_BUILDER]: 'Query Builder',
  [ExplorePageModes.DATA_VISUALISER]: 'Visualise Data',
};

interface ExplorePageAttrs extends PageWithTraceAttrs {
  readonly sqlModulesPlugin: SqlModulesPlugin;
  readonly state: ExplorePageState;
}

export class ExplorePage implements m.ClassComponent<ExplorePageAttrs> {
  renderVisualiseDataMenuItems(node: QueryNode, state: ExplorePageState) {
    return m(MenuItem, {
      label: 'Visualise Data',
      icon: Icons.Chart,
      onclick: () => {
        state.activeQueryNode = node;
        state.selectedMode = ExplorePageModes.DATA_VISUALISER;
      },
    });
  }

  view({attrs}: m.CVnode<ExplorePageAttrs>) {
    const {trace, state} = attrs;

    const queryNode = state.rootQueryNode;

    return m(
      '.page.explore-page',
      m(
        '.explore-page__header',
        m('h1', `Explore Page: ${ExplorePageModeToLabel[state.selectedMode]}`),
        m('span', {style: {flexGrow: 1}}),
        state.selectedMode === ExplorePageModes.QUERY_BUILDER
          ? m(Button, {
              label: 'Reset',
              intent: Intent.Primary,
              onclick: () => {
                attrs.state.rootQueryNode = undefined;
              },
            })
          : m(Button, {
              label: 'Back to Query Builder',
              intent: Intent.Primary,
              onclick: () => {
                state.selectedMode = ExplorePageModes.QUERY_BUILDER;
              },
            }),
      ),

      state.selectedMode === ExplorePageModes.QUERY_BUILDER &&
        m(QueryBuilder, {
          trace: attrs.trace,
          sqlModules: attrs.sqlModulesPlugin.getSqlModules(),
          onRootNodeCreated(arg) {
            attrs.state.rootQueryNode = arg;
          },
          rootNode: attrs.state.rootQueryNode,
          visualiseDataMenuItems: (node: QueryNode) =>
            this.renderVisualiseDataMenuItems(node, state),
        }),
      state.selectedMode === ExplorePageModes.DATA_VISUALISER &&
        queryNode !== undefined &&
        m(DataVisualiser, {
          trace,
          state,
        }),
    );
  }
}
