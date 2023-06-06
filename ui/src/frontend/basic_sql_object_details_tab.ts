// Copyright (C) 2023 The Android Open Source Project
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

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {ColumnType} from '../common/query_result';
import {globals} from './globals';
import m from 'mithril';
import {dictToTree, Tree} from './widgets/tree';
import {sqlValueToString} from './sql_utils';
import {DetailsShell} from './widgets/details_shell';
import {GridLayout} from './widgets/grid_layout';
import {Section} from './widgets/section';

export interface ColumnConfig {
  displayName?: string;
}

export type Columns = { [columnName: string]: ColumnConfig}

export interface BasicSqlObjectDetailsTabConfig {
  sqlTableName: string;
  id: number;
  title: string;
  columns?: Columns;
}

export class BasicSqlObjectDetailsTab extends
    BottomTab<BasicSqlObjectDetailsTabConfig> {
  static readonly kind = 'org.perfetto.BasicDetailsTab';

  data: {[key: string]: ColumnType}|undefined;

  static create(args: NewBottomTabArgs): BasicSqlObjectDetailsTab {
    return new BasicSqlObjectDetailsTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    const queryResult = this.engine
        .query(`select * from ${this.config.sqlTableName} 
         where id = ${this.config.id}`);
    if (queryResult === undefined) {
      return;
    }
    queryResult.then((queryResult) => {
      this.data = queryResult.firstRow({});
      globals.rafScheduler.scheduleFullRedraw();
    });
  }

  viewTab() {
    if (this.data === undefined) {
      return m('h2', 'Loading');
    }

    const args: {[key: string]: m.Child} = {};
    if (this.config.columns !== undefined) {
      for (const key of Object.keys(this.config.columns)) {
        let argKey = key;
        if (this.config.columns[key].displayName !== undefined) {
          argKey = this.config.columns[key].displayName!;
        }
        args[argKey] = sqlValueToString(this.data[key]);
      }
    } else {
      for (const key of Object.keys(this.data)) {
        args[key] = sqlValueToString(this.data[key]);
      }
    }
    return m(
        DetailsShell,
        {
          title: this.config.title,
        },
        m(
            GridLayout,
            m(
                Section,
                {title: 'Details'},
                m(Tree, dictToTree(args)),
                ),
            m(Section, {title: 'Arguments'}, dictToTree(args)),
            ),
    );
  }

  getTitle(): string {
    return this.config.title;
  }

  isLoading() {
    return this.data === undefined;
  }

  renderTabCanvas() {
    return;
  }
}

bottomTabRegistry.register(BasicSqlObjectDetailsTab);
