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
import {dictToTree} from './widgets/tree';
import {SqlValueToString} from './sql_utils';

export const CUSTOM_DETAILS_PANEL_TYPE = 'org.perfetto.BasicDetailsTab';

export interface ColumnConfig {
  displayName?: string;
}

export type Columns = { [columnName: string]: ColumnConfig}

export interface CustomDetailsTabConfig {
  sqlTableName: string;
  id: number;
  title: string;
  columns?: Columns;
}

export class CustomDetailsTab extends
    BottomTab<CustomDetailsTabConfig> {
  static readonly kind = 'org.perfetto.BasicDetailsTab';

  data: {[key: string]: ColumnType}|undefined;

  static create(args: NewBottomTabArgs): CustomDetailsTab {
    return new CustomDetailsTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.engine
        .query(`select * from ${this.config.sqlTableName} where id = ${
            this.config.id}`)
        .then((queryResult) => {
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
        args[argKey] = SqlValueToString(this.data[key]);
      }
    } else {
      for (const key of Object.keys(this.data)) {
        args[key] = SqlValueToString(this.data[key]);
      }
    }
    return m(
        '.details-panel',
        m('header.overview', m('span', `${this.data['name']}`)),
        m('.details-table-multicolumn',
          {
            style: {
              'user-select': 'text',
            },
          },
          m('.half-width-panel', dictToTree(args))));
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

bottomTabRegistry.register(CustomDetailsTab);
