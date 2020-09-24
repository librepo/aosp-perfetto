// Copyright (C) 2018 The Android Open Source Project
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

import {Actions} from '../common/actions';
import {Engine} from '../common/engine';
import {iter, STR} from '../common/query_iterator';

import {Controller} from './controller';
import {globals} from './globals';

export class MetricsController extends Controller<'main'> {
  private engine: Engine;
  // private queryInProgress : boolean = false;
  private currentlyRunningMetric?: string;

  constructor(args: {engine: Engine}) {
    super('main');
    this.engine = args.engine;
    this.setup().finally(() => {
      this.run();
    });
  }

  private async getMetricNames() {
    const metrics = [];
    const it = iter(
        {
          name: STR,
        },
        await this.engine.query('select name from trace_metrics'));
    for (let i = 0; it.valid(); ++i, it.next()) {
      metrics.push(it.row.name);
    }
    return metrics;
  }

  private async setup() {
    const metrics = await this.getMetricNames();
    globals.dispatch(Actions.setAvailableMetrics({metrics}));
  }

  private async computeMetric(name: string) {
    this.currentlyRunningMetric = name;
    const metricResult = await this.engine.computeMetric([name]);
    if (metricResult.error) {
      globals.dispatch(
          Actions.setMetricError({name, error: metricResult.error}));
    } else {
      globals.dispatch(Actions.setMetricResults(
          {name, resultString: metricResult.metricsAsPrototext}));
    }
    this.currentlyRunningMetric = undefined;
  }

  run() {
    const {requestedMetric} = globals.state.metrics;
    if (!requestedMetric || this.currentlyRunningMetric === requestedMetric) {
      return;
    }
    this.computeMetric(requestedMetric);
  }
}
