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

import m from 'mithril';

import {DetailsShell} from '../../../widgets/details_shell';
import {EngineProxy} from '../../../public';
import {uuidv4} from '../../../base/uuid';
import {BottomTab, NewBottomTabArgs} from '../../bottom_tab';
import {Column} from '../../sql_table/column';
import {VegaView} from '../../../widgets/vega_view';
import {addBottomTab} from '../../../common/add_bottom_tab';
import {Row} from '../../../trace_processor/query_result';
import {Duration} from '../../../base/time';

interface HistogramTabConfig {
  displayName?: string;
  column: Column;
  data?: Row[];
}

export function addHistogramTab(
  config: HistogramTabConfig,
  engine: EngineProxy,
): void {
  const histogramTab = new HistogramTab({
    config,
    engine,
    uuid: uuidv4(),
  });

  addBottomTab(histogramTab, 'histogramTab#');
}

export class HistogramTab extends BottomTab<HistogramTabConfig> {
  static readonly kind = 'dev.perfetto.HistogramTab';

  constructor(args: NewBottomTabArgs<HistogramTabConfig>) {
    super(args);
  }

  static create(args: NewBottomTabArgs<HistogramTabConfig>): HistogramTab {
    return new HistogramTab(args);
  }

  private filterData(data: Row[] = []) {
    const filteredData: Row[] = [];
    const xType =
      data.length > 0 &&
      typeof data[0][this.config.column.expression] === 'bigint'
        ? 'quantitative'
        : 'nominal';

    for (const row of data) {
      const rowVal = row[this.config.column.expression];
      filteredData.push({
        [this.config.column.expression]:
          typeof rowVal === 'bigint'
            ? Duration.fromRaw(rowVal).toString()
            : rowVal,
      });
    }

    return {filteredData, xType};
  }

  viewTab() {
    const {filteredData, xType} = this.filterData(this.config.data);
    const sort =
      xType === 'nominal'
        ? `{
      "op": "count",
      "order": "descending"
    }`
        : 'false';

    return m(
      DetailsShell,
      {
        title: this.getTitle(),
        description: `Shows the count distribution for ${this.config.column.title.toLowerCase()}`,
        buttons: [],
      },
      m(
        '.histogram',
        m(VegaView, {
          spec: `
            {
              "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
              "data": {
                "values": ${JSON.stringify(filteredData)}
              },
              "mark": "bar",
              "encoding": {
                "x": {
                  "bin": ${xType === 'quantitative'},
                  "field": "${this.config.column.expression}",
                  "type": "${xType}",
                  "title": "${this.config.column.title}",
                  "sort": ${sort}
                },
                "y": {
                  "aggregate": "count",
                  "title": "Count"
                }
              }
            }
          `,
          data: {},
        }),
      ),
    );
  }

  getTitle(): string {
    return `${this.config.column.title} Histogram`;
  }
}
