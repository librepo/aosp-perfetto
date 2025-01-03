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
import {QueryBuilder, QueryBuilderTable} from './query_builder';
import {DataSourceViewer} from './data_source_viewer';

interface ExplorePageV2Attrs extends PageWithTraceAttrs {
  readonly plugin: SqlModulesPlugin;
}

export class ExplorePageV2 implements m.ClassComponent<ExplorePageV2Attrs> {
  private mainTable?: QueryBuilderTable;

  view({attrs}: m.CVnode<ExplorePageV2Attrs>) {
    return m(
      '.page.explore-page',
      m(QueryBuilder, {
        trace: attrs.trace,
        sqlModules: attrs.plugin.getSqlModules(),
        mainTable: this.mainTable,
        onTableChanged: (arg) => {
          this.mainTable = arg;
        },
      }),
      this.mainTable &&
        m(DataSourceViewer, {
          trace: attrs.trace,
          plugin: attrs.plugin,
          mainTable: this.mainTable,
        }),
    );
  }
}
