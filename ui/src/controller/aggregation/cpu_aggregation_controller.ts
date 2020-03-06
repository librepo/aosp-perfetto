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

import {Column} from '../../common/aggregation_data';
import {Engine} from '../../common/engine';
import {Sorting, TimestampedAreaSelection} from '../../common/state';
import {toNs} from '../../common/time';

import {AggregationController} from './aggregation_controller';


export class CpuAggregationController extends AggregationController {
  async createAggregateView(
      engine: Engine, selectedArea: TimestampedAreaSelection) {
    await engine.query(`drop view if exists ${this.kind};`);
    const area = selectedArea.area;
    if (area === undefined) return false;

    const cpusInTrace = await engine.getCpus();
    const selectedCpuTracks =
        cpusInTrace.filter(x => area.tracks.includes((x + 1).toString()));
    if (selectedCpuTracks.length === 0) return false;

    const query = `create view ${this.kind} as
        SELECT process.name as process_name, pid, thread.name as thread_name,
        tid, sum(dur) AS total_dur,
        sum(dur)/count(1) as avg_dur,
        count(1) as occurrences
        FROM process
        JOIN thread USING(upid)
        JOIN thread_state USING(utid)
        WHERE cpu IN (${selectedCpuTracks}) AND
        state = "Running" AND
        thread_state.ts + thread_state.dur > ${toNs(area.startSec)} AND
        thread_state.ts < ${toNs(area.endSec)} group by utid`;

    await engine.query(query);
    return true;
  }

  getColumnIds() {
    return [
      'process_name',
      'pid',
      'thread_name',
      'tid',
      'total_dur',
      'avg_dur',
      'occurrences'
    ];
  }

  getTabName() {
    return 'CPU Slices';
  }

  getDefaultSorting(): Sorting {
    return {column: 'total_dur', direction: 'DESC'};
  }

  Column(id: string, numRows: number): Column {
    switch (id) {
      case 'process_name':
        return {
          title: 'Process',
          kind: 'STRING',
          data: new Uint16Array(numRows),
          columnId: id
        };
      case 'pid':
        return {
          title: 'PID',
          kind: 'NUMBER',
          data: new Uint16Array(numRows),
          columnId: id
        };
      case 'thread_name':
        return {
          title: 'Thread',
          kind: 'STRING',
          data: new Uint16Array(numRows),
          columnId: id
        };
      case 'tid':
        return {
          title: 'TID',
          kind: 'NUMBER',
          data: new Uint16Array(numRows),
          columnId: id
        };
      case 'total_dur':
        return {
          title: 'Wall duration (ms)',
          kind: 'TIMESTAMP_NS',
          data: new Float64Array(numRows),
          columnId: id
        };
      case 'avg_dur':
        return {
          title: 'Avg Wall duration (ms)',
          kind: 'TIMESTAMP_NS',
          data: new Float64Array(numRows),
          columnId: id
        };
      case 'occurrences':
        return {
          title: 'Occurrences',
          kind: 'NUMBER',
          data: new Uint16Array(numRows),
          columnId: id
        };
      default:
        throw new Error(
            `Column name: ${id} does not match known column types.`);
    }
  }
}
