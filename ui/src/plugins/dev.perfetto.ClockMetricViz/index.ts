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

import {
  EngineProxy,
  MetricVisualization,
  PluginContext,
  Store,
  TracePlugin,
} from '../../public';

interface State {}

class ClockMetricVizPlugin implements TracePlugin {
  static migrate(_initialState: unknown): State {
    return {};
  }

  constructor(_store: Store<State>, _engine: EngineProxy) {
    // No-op
  }

  dispose(): void {
    // No-op
  }

  metricVisualizations(): MetricVisualization[] {
    return [{
      metric: 'android_camera',
      name: 'Boottime vs. Monotonic',
      visualization: '',
    }];
  }
}

export const plugin = {
  pluginId: 'dev.perfetto.ClockMetricVizPlugin',
  activate(ctx: PluginContext) {
    ctx.registerTracePluginFactory(ClockMetricVizPlugin);
  },
};
