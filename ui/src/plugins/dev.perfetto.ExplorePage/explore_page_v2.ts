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
import {
  QueryBuilder,
  QueryBuilderAttrs,
  QueryBuilderState,
} from './query_builder';
import {
  DataSourceViewer,
  DataSourceAttrs,
  DataSourceViewerState,
} from './data_source_viewer';

export interface ExplorePageState {
  readonly qbState: QueryBuilderState;
  readonly dsState: DataSourceViewerState;
}

interface ExplorePageV2Attrs extends PageWithTraceAttrs {
  readonly plugin: SqlModulesPlugin;
  readonly state: ExplorePageState;
}

export class ExplorePageV2 implements m.ClassComponent<ExplorePageV2Attrs> {
  view({attrs}: m.CVnode<ExplorePageV2Attrs>) {
    // Take care of all async dependencies.
    const qbState = attrs.state.qbState;

    const qbAttrs: QueryBuilderAttrs = {
      trace: attrs.trace,
      sqlModules: attrs.plugin.getSqlModules(),
      state: attrs.state.qbState,
    };

    const dsAttrs: DataSourceAttrs = {
      trace: attrs.trace,
      plugin: attrs.plugin,
      state: attrs.state.dsState,
    };

    return m(
      '.page.explore-page',
      m(QueryBuilder, qbAttrs),
      qbState.mainTable && m(DataSourceViewer, dsAttrs),
    );
  }
}
