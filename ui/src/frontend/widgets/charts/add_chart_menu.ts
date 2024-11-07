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
import {MenuItem, MenuItemAttrs} from '../../../widgets/menu';
import {Icons} from '../../../base/semantic_icons';
<<<<<<< PATCH SET (690e82 ui: Display histogram in explore page.)
import {Chart, ChartConfig, ChartOption, toTitleCase} from './chart';

export class AddChartMenuItem {
  constructor(
    private readonly chartOptions: ChartOption[],
    private readonly addChart: (chart: Chart) => void,
  ) {}

  private renderAddChartOptions(config: ChartConfig): m.Children {
    const options: m.Children = [];

    this.chartOptions.map((option) => {
      const menuItemAttrs: MenuItemAttrs = {
        label: toTitleCase(option),
        onclick: () => this.addChart({option, config}),
      };

      options.push(m(MenuItem, menuItemAttrs));
    });

    return options;
  }

  renderWithChartConfig(config: ChartConfig) {
    return m(
      MenuItem,
      {label: 'Add chart', icon: Icons.Chart},
      this.renderAddChartOptions(config),
||||||| BASE
=======
import {ChartConfig, ChartOption, toTitleCase} from './chart';

interface AddChartMenuItemAttrs {
  chartConfig: ChartConfig;
  chartOptions: ChartOption[];
  addChart(option: ChartOption, config: ChartConfig): void;
}

export class AddChartMenuItem
  implements m.ClassComponent<AddChartMenuItemAttrs>
{
  private readonly config: ChartConfig;
  private readonly chartOptions: ChartOption[];
  private readonly addChart: (option: ChartOption, config: ChartConfig) => void;

  constructor({attrs}: m.Vnode<AddChartMenuItemAttrs>) {
    this.config = attrs.chartConfig;
    this.chartOptions = attrs.chartOptions;
    this.addChart = attrs.addChart;
  }

  private renderAddChartOptions(): m.Children {
    const options: m.Children = [];

    this.chartOptions.map((option) => {
      const menuItemAttrs: MenuItemAttrs = {
        label: toTitleCase(option),
        onclick: () => this.addChart(option, this.config),
      };

      options.push(m(MenuItem, menuItemAttrs));
    });

    return options;
  }

  view() {
    return m(
      MenuItem,
      {label: 'Add chart', icon: Icons.Chart},
      this.renderAddChartOptions(),
>>>>>>> BASE      (34eff9 ui: Created "Add chart" menu.)
    );
  }
}
