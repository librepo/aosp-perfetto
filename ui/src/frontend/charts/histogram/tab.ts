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
import {DetailsShell} from '../../../widgets/details_shell';
import {Spinner} from '../../../widgets/spinner';
import {Filter, filterTitle} from '../../widgets/sql/table/column';
import {HistogramState} from './state';
import {Trace} from '../../../public/trace';
import {addEphemeralTab} from '../../../common/add_ephemeral_tab';
import {Tab} from '../../../public/tab';
import {Histogram} from './histogram';

interface HistogramTabConfig {
  columnTitle: string; // Human readable column name (ex: Duration)
  sqlColumn: string; // SQL column name (ex: dur)
  filters?: Filter[]; // Filters applied to SQL table
  tableDisplay?: string; // Human readable table name (ex: slices)
  query: string; // SQL query for the underlying data
  aggregationType?: 'nominal' | 'quantitative'; // Aggregation type.
}

export function addHistogramTab(
  config: HistogramTabConfig,
  trace: Trace,
): void {
  addEphemeralTab('histogramTab', new HistogramTab(trace, config));
}

export class HistogramTab implements Tab {
  private state: HistogramState;

  constructor(
    trace: Trace,
    private readonly config: HistogramTabConfig,
  ) {
    this.state = new HistogramState(
      trace.engine,
      config.query,
      config.sqlColumn,
      config.aggregationType,
    );
  }

  render() {
    const data = this.state.data;
    if (data === undefined) {
      return m(Spinner);
    }
    return m(
      DetailsShell,
      {
        title: this.getTitle(),
        description: this.getDescription(),
      },
      m(Histogram, {
        sqlColumn: this.config.sqlColumn,
        columnTitle: this.config.columnTitle,
        binAxisType: data.chartConfig.binAxisType,
        binAxis: data.chartConfig.binAxis,
        countAxis: data.chartConfig.countAxis,
        sort: data.chartConfig.sort,
        isBinned: data.chartConfig.isBinned,
        labelLimit: data.chartConfig.labelLimit,
      }),
    );
  }

  getTitle(): string {
    return `${this.toTitleCase(this.config.columnTitle)} ${
      this.state.data?.chartConfig.binAxisType === 'quantitative'
        ? 'Histogram'
        : 'Counts'
    }`;
  }

  getDescription(): string {
    let desc = `Count distribution for ${this.config.tableDisplay ?? ''} table`;

    if (this.config.filters) {
      desc += ' where ';
      desc += this.config.filters.map((f) => filterTitle(f)).join(', ');
    }

    return desc;
  }

  toTitleCase(s: string): string {
    const words = s.split(/\s/);

    for (let i = 0; i < words.length; ++i) {
      words[i] = words[i][0].toUpperCase() + words[i].substring(1);
    }

    return words.join(' ');
  }

  isLoading(): boolean {
    return this.state.data === undefined;
  }
}
