// Copyright (C) 2019 The Android Open Source Project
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

import * as m from 'mithril';

import {AggregateData} from '../common/aggregation_data';

import {globals} from './globals';
import {Panel} from './panel';

export interface AggregationPanelAttrs {
  kind: 'CPU';
}

export class AggregationPanel extends Panel<AggregationPanelAttrs> {
  view({attrs}: m.CVnode<AggregationPanelAttrs>) {
    // In the future we will get different data based on the kind.
    if (attrs.kind !== 'CPU') return;
    const data = globals.aggregateCpuData;
    return m(
        '.details-panel',
        m('.details-panel-heading.aggregation',
          m('table', m('tr', data.columns.map(col => (m('th', col.title)))))),
        m(
            '.details-table.aggregation',
            m('table', this.getRows(data)),
            ));
  }

  getRows(data: AggregateData) {
    if (data.columns.length === 0) return;
    const rows = [];
    for (let i = 0; i < data.columns[0].data.length; i++) {
      const row = [];
      for (let j = 0; j < data.columns.length; j++) {
        switch (data.columns[j].kind) {
          case 'PROCESS':
            row.push(
                m('td',
                  `${data.strings[data.columns[j].data[i] as number]} ${
                      data.pid ? `[${data.pid[j]}]` : ''}`));
            break;
          case 'THREAD':
            row.push(
                m('td',
                  `${data.strings[data.columns[j].data[i] as number]} ${
                      data.tid ? `[${data.tid[j]}]` : ''}`));
            break;
          case 'TIMESTAMP':
            row.push(m('td', `${data.columns[j].data[i] as number / 1000000}`));
            break;
          default:
            row.push(m('td', `${data.columns[j].data[i]}`));
            break;
        }
      }
      rows.push(m('tr', [row]));
    }
    return rows;
  }

  renderCanvas() {}
}