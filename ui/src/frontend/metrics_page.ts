// Copyright (C) 2020 The Android Open Source Project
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

import {
  error,
  isError,
  isPending,
  pending,
  Result,
  success,
} from '../base/result';
import {EngineProxy} from '../common/engine';
import {STR} from '../common/query_result';
import {raf} from '../core/raf_scheduler';

import {globals} from './globals';
import {createPage} from './pages';
import {Select} from './widgets/select';
import {Spinner} from './widgets/spinner';

type Format = 'json'|'prototext'|'proto';
const FORMATS: Format[] = ['json', 'prototext', 'proto'];

    function getEngine():
        EngineProxy|undefined {
          const engineId = globals.getCurrentEngine()?.id;
          if (engineId === undefined) {
            return undefined;
          }
          const engine = globals.engines.get(engineId)?.getProxy('MetricsPage');
          return engine;
        }

async function getMetrics(engine: EngineProxy):
    Promise<string[]> {
      const metrics: string[] = [];
      const metricsResult =
          await engine.query('select name from trace_metrics');
      for (const it = metricsResult.iter({name: STR}); it.valid(); it.next()) {
        metrics.push(it.name);
      }
      return metrics;
    }

async function getMetric(engine: EngineProxy, metric: string, format: Format):
    Promise<string> {
      const result = await engine.computeMetric([metric], format);
      if (result instanceof Uint8Array) {
        return `Uint8Array<len=${result.length}>`;
      } else {
        return result;
      }
    }


class MetricsController {
  engine: EngineProxy;
  private _metrics: string[];
  private _selected?: string;
  private _result: Result<string>;
  private _format: Format;

  constructor(engine: EngineProxy) {
    this.engine = engine;
    this._metrics = [];
    this._result = success('');
    this._format = 'json';
    getMetrics(this.engine).then((metrics) => {
      this._metrics = metrics;
    });
  }

  get metrics(): string[] {
    return this._metrics;
  }

  set selected(metric: string|undefined) {
    if (this._selected === metric) {
      return;
    }
    this._selected = metric;
    this.update();
  }

  get selected(): string|undefined {
    return this._selected;
  }

  set format(format: Format) {
    if (this._format === format) {
      return;
    }
    this._format = format;
    this.update();
  }

  get format(): Format {
    return this._format;
  }

  get result(): Result<string> {
    return this._result;
  }

  private update() {
    const selected = this._selected;
    const format = this._format;
    if (selected === undefined) {
      this._result = success('');
    } else {
      this._result = pending();
      getMetric(this.engine, selected, format)
          .then((result) => {
            if (this._selected === selected && this._format === format) {
              this._result = success(result);
            }
          })
          .catch((e) => {
            if (this._selected === selected && this._format === format) {
              this._result = error(e);
            }
          })
          .finally(() => {
            raf.scheduleFullRedraw();
          });
    }
    raf.scheduleFullRedraw();
  }
}

interface MetricResultAttrs {
  result: Result<string>;
}

class MetricResultView implements m.ClassComponent<MetricResultAttrs> {
  view({attrs}: m.CVnode<MetricResultAttrs>) {
    const result = attrs.result;
    if (isPending(result)) {
      return m(Spinner);
    }

    if (isError(result)) {
      return m('pre.metric-error', result.error);
    }

    return m('pre', result.data);
  }
}

interface MetricPickerAttrs {
  controller: MetricsController;
}

class MetricPicker implements m.ClassComponent<MetricPickerAttrs> {
  view({attrs}: m.CVnode<MetricPickerAttrs>) {
    const {controller} = attrs;
    return m('.metrics-page-picker', [
      m(Select,
        {
          oninput: (e: Event) => {
            if (!e.target) return;
            controller.selected = (e.target as HTMLSelectElement).value;
          },
        },
        controller.metrics.map(
            (metric) =>
                m('option',
                  {
                    value: metric,
                    key: metric,
                    selected: controller.selected === metric,
                  },
                  metric))),
      m(
          Select,
          {
            oninput: (e: Event) => {
              if (!e.target) return;
              controller.format =
                  (e.target as HTMLSelectElement).value as Format;
            },
          },
          FORMATS.map((f) => {
            return m('option', {
              selected: controller.format === f,
              value: f,
              label: f,
            });
          }),
          ),
    ]);
  }
}


class MetricPageContents implements m.ClassComponent {
  controller?: MetricsController;

  oncreate() {
    const engine = getEngine();
    if (engine !== undefined) {
      this.controller = new MetricsController(engine);
    }
  }

  view() {
    const controller = this.controller;
    if (controller === undefined) {
      return [];
    }
    return [
      m(MetricPicker, {
        controller,
      }),
      m(MetricResultView, {result: controller.result}),
    ];
  }
}

export const MetricsPage = createPage({
  view() {
    return m('.metrics-page', m(MetricPageContents));
  },
});
