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
import {DetailsShell} from '../../../../widgets/details_shell';
import {filterTitle} from '../../../widgets/sql/table/column';
import {Trace} from '../../../../public/trace';
import {addEphemeralTab} from '../../../../common/add_ephemeral_tab';
import {Tab} from '../../../../public/tab';
import {Histogram, HistogramConfig} from './histogram';

export function addHistogramTab(config: HistogramConfig, trace: Trace): void {
  addEphemeralTab('histogramTab', new HistogramTab(trace, config));
}

export class HistogramTab implements Tab {
  private histogramView: Histogram;

  constructor(
    trace: Trace,
    private readonly config: HistogramConfig,
  ) {
    this.histogramView = new Histogram(trace, config);
  }

  render() {
    return m(
      DetailsShell,
      {
        title: this.getTitle(),
        description: this.getDescription(),
      },
      this.histogramView.render(),
    );
  }

  getTitle(): string {
    return `${this.toTitleCase(this.config.columnTitle)} ${
      this.histogramView.state.data?.chartConfig.binAxisType === 'quantitative'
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
    return this.histogramView.state.data === undefined;
  }
}
