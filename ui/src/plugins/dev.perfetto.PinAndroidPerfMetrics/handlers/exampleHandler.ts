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

import {MetricHandler, ExampleMetricData} from './metricUtils';
import {PluginContextTrace} from '../../../public';
import {SimpleSliceTrackConfig} from '../../../frontend/simple_slice_track';
import {
  addAndPinSliceTrack,
  TrackType,
} from '../../dev.perfetto.AndroidCujs/trackUtils';
import {PLUGIN_ID} from '../pluginId';

class ExampleMetricHandler implements MetricHandler {
  /**
   * Matches metric key & return parsed data if successful.
   *
   * @param {string} metricKey The metric key to match.
   * @returns {ExampleMetricData | undefined} Parsed data or undefined if no match.
   */
  public match(metricKey: string): ExampleMetricData | undefined {
    const matcher = /your_regex_here_(?<field1>.*)-(?<field2>.*)/;
    const match = matcher.exec(metricKey);
    if (!match?.groups) {
      return undefined;
    }
    const metricData: ExampleMetricData = {
      field1: match.groups.field1,
      field2: match.groups.field2,
    };
    return metricData;
  }

  /**
   * Adds the debug tracks for <your metric type here>
   * registerStaticTrack used when plugin adds tracks onTraceload()
   * addDebugSliceTrack used for adding tracks using the command
   *
   * @param {ExampleMetricData} metricData Parsed metric data for the <your metric>
   * @param {PluginContextTrace} ctx PluginContextTrace for trace related properties and methods
   * @param {TrackType} type 'static' for onTraceload and 'debug' for command
   * @returns {void} Adds <your metric debug tracks>
   */
  public addMetricTrack(
    metricData: ExampleMetricData,
    ctx: PluginContextTrace,
    type: TrackType,
  ): void {
    // TODO: b/349502258 - Refactor to single API
    const {config: exampleMetricConfig, trackName: trackName} =
      this.exampleMetricTrackConfig(metricData);
    const uri = `${PLUGIN_ID}#ExampleMetricHandler#${metricData}`;

    addAndPinSliceTrack(ctx, exampleMetricConfig, trackName, type, uri);
  }

  private exampleMetricTrackConfig(metricData: ExampleMetricData): {
    config: SimpleSliceTrackConfig;
    trackName: string;
  } {
    const exampleMetricDebugQuery = `
      your sql query source for the debug track using '${metricData.field1}' and '${metricData.field2}'`;

    const exampleMetricDebugTrack: SimpleSliceTrackConfig = {
      data: {
        sqlSource: exampleMetricDebugQuery,
        columns: ['id', 'ts', 'dur'],
      },
      columns: {ts: 'ts', dur: 'dur', name: 'id'},
      argColumns: ['id', 'ts', 'dur'],
    };

    const trackName = 'Your Track name';

    return {config: exampleMetricDebugTrack, trackName: trackName};
  }
}

export const exampleMetricHandlerInstance = new ExampleMetricHandler();
