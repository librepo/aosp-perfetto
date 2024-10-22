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
import {stringifyJsonWithBigints} from '../../../base/json_utils';
import {VegaView} from '../../../widgets/vega_view';
import {ChartConfig} from './state';
import {Row} from '../../../trace_processor/query_result';

interface HistogramAttrs extends ChartConfig {
  readonly rows: Row[];
  sqlColumn: string;
  columnTitle: string;
}

export class Histogram implements m.ClassComponent<HistogramAttrs> {
  view({attrs}: m.Vnode<HistogramAttrs>) {
    const {
      rows,
      sqlColumn,
      columnTitle,
      binAxisType,
      binAxis,
      countAxis,
      sort,
      isBinned,
      labelLimit,
    } = attrs;

    return m(VegaView, {
      spec: `
        {
          "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
          "mark": "bar",
          "data": {
            "values": ${stringifyJsonWithBigints(rows)}
          },
          "encoding": {
            "${binAxis}": {
              "bin": ${isBinned},
              "field": "${sqlColumn}",
              "type": "${binAxisType}",
              "title": "${columnTitle}",
              "sort": ${sort},
              "axis": {
                "labelLimit": ${labelLimit}
              }
            },
            "${countAxis}": {
              "aggregate": "count",
              "title": "Count"
            }
          }
        }
      `,
      data: {},
    });
  }
}
