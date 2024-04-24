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

import {exists} from '../../base/utils';
import {ColumnDef} from '../../common/aggregation_data';
import {Area, Sorting} from '../../common/state';
import {globals} from '../../frontend/globals';
import {Engine} from '../../trace_processor/engine';
import {CPU_SLICE_TRACK_KIND} from '../../tracks/cpu_slices';

import {AggregationController} from './aggregation_controller';

export class CpuPowerAggregationController extends AggregationController {

  selectedCpusWindow?: number[];

  async createAggregateView(engine: Engine, area: Area) {
    await engine.query(`drop view if exists ${this.kind};`);

    const selectedCpus: number[] = [];
    for (const trackKey of area.tracks) {
      const track = globals.state.tracks[trackKey];
      if (track?.uri) {
        const trackInfo = globals.trackManager.resolveTrackInfo(track.uri);
        if (trackInfo?.kind === CPU_SLICE_TRACK_KIND) {
          exists(trackInfo.cpu) && selectedCpus.push(trackInfo.cpu);
        }
      }
    }
    if (selectedCpus.length === 0) return false;
    this.selectedCpusWindow = selectedCpus;

    var cpu_group_by_str = ``;
    for (var cpu of this.selectedCpusWindow) {
      cpu_group_by_str = cpu_group_by_str + `freq_` + cpu + `, idle_` + cpu + `,`
    }

    const query = `INCLUDE PERFETTO MODULE wattson.system_state;
        DROP TABLE IF EXISTS wattson_time_window;
        CREATE TABLE wattson_time_window
        AS
        SELECT
          ${area.start} AS ts,
          ${area.end} - ${area.start} AS dur;
        DROP TABLE IF EXISTS time_window_intersect;
        CREATE VIRTUAL TABLE time_window_intersect
          USING SPAN_JOIN(wattson_system_states, wattson_time_window);

        DROP VIEW IF EXISTS ${this.kind};
        CREATE VIEW ${this.kind} AS
        SELECT
          sum(dur) / 1000 AS dur_us,
          SUM(l3_hit_count) AS l3_hit_count,
          SUM(l3_miss_count) AS l3_miss_count,`
          + cpu_group_by_str +
          `suspended
        FROM time_window_intersect
        GROUP BY `
        + cpu_group_by_str +
          `suspended`;

    await engine.query(query);
    return true;
  }

  getTabName() {
    return 'Wattson power';
  }

  async getExtra() {}

  getDefaultSorting(): Sorting {
    return {column: 'dur_us', direction: 'DESC'};
  }

  getColumnDefinitions(): ColumnDef[] {
    if (this.selectedCpusWindow === undefined) return [];

    var columns = [
      {
        title: 'duration (us)',
        kind: 'NUMBER',
        columnConstructor: Float64Array,
        columnId: 'dur_us',
      },
      {
        title: 'cpu_suspended',
        kind: 'NUMBER',
        columnConstructor: Uint16Array,
        columnId: 'suspended',
      },
    ];

    for (var cpu of this.selectedCpusWindow) {
      columns.push({
        title: `CPU${cpu} frequency`,
        kind: `NUMBER`,
        columnConstructor: Float64Array,
        columnId: `freq_${cpu}`,
      });
      columns.push({
        title: `CPU${cpu} idle state`,
        kind: `NUMBER`,
        columnConstructor: Float64Array,
        columnId: `idle_${cpu}`,
      });
    }

    // leave these in right most columns because some traces won't have these
    columns.push(
      {
        title: 'l3_hit_count',
        kind: 'NUMBER',
        columnConstructor: Uint16Array,
        columnId: 'l3_hit_count',
      },
      {
        title: 'l3_miss_count',
        kind: 'NUMBER',
        columnConstructor: Uint16Array,
        columnId: 'l3_miss_count',
      },
    );

    return columns;
  }
}
