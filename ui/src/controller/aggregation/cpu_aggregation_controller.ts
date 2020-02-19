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

import {AggregateData} from '../../common/aggregation_data';
import {Engine} from '../../common/engine';
import {TimestampedAreaSelection} from '../../common/state';
import {toNs} from '../../common/time';
import {globals} from '../globals';

import {AggregationController} from './aggregation_controller';


export class CpuAggregationController extends AggregationController {
  async onAreaSelectionChange(
      engine: Engine, selectedArea: TimestampedAreaSelection) {
    engine.getCpus().then(cpusInTrace => {
      const area = selectedArea.area;
      if (area === undefined) {
        globals.publish('AggregateCpuData', {columns: [], strings: []});
        return;
      }

      const selectedCpuTracks =
          cpusInTrace.filter(x => area.tracks.includes((x + 1).toString()));

      const query =
          `SELECT process.name, pid, thread.name, tid, sum(dur) AS total_dur,
      sum(dur)/count(1) as avg_dur,
      count(1) as occurences
      FROM process
      JOIN thread USING(upid)
      JOIN thread_state USING(utid)
      WHERE cpu IN (${selectedCpuTracks}) AND
      state = "Running" AND
      thread_state.ts + thread_state.dur > ${toNs(area.startSec)} AND
      thread_state.ts < ${toNs(area.endSec)}
      GROUP BY utid ORDER BY total_dur DESC`;

      engine.query(query).then(result => {
        if (globals.state.frontendLocalState.selectedArea.lastUpdate >
            selectedArea.lastUpdate) {
          return;
        }

        const numRows = +result.numRecords;
        const aggregateData: AggregateData = {
          columns: [
            {title: 'Process', kind: 'PROCESS', data: new Uint16Array(numRows)},
            {title: 'Thread', kind: 'THREAD', data: new Uint16Array(numRows)},
            {
              title: 'Wall duration (ms)',
              kind: 'TIMESTAMP',
              data: new Float64Array(numRows)
            },
            {
              title: 'Avg Wall duration (ms)',
              kind: 'TIMESTAMP',
              data: new Float64Array(numRows)
            },
            {
              title: 'Occurrences',
              kind: 'DEFAULT',
              data: new Uint16Array(numRows)
            }
          ],
          strings: [],
          pid: new Uint32Array(numRows),
          tid: new Uint32Array(numRows),
        };

        const stringIndexes = new Map<string, number>();
        function internString(str: string) {
          let idx = stringIndexes.get(str);
          if (idx !== undefined) return idx;
          idx = aggregateData.strings.length;
          aggregateData.strings.push(str);
          stringIndexes.set(str, idx);
          return idx;
        }

        for (let row = 0; row < numRows; row++) {
          const cols = result.columns;
          aggregateData.columns[0].data[row] =
              internString(cols[0].stringValues![row]);
          aggregateData.pid![row] = cols[1].longValues![row] as number;
          aggregateData.columns[1].data[row] =
              internString(cols[2].stringValues![row]);
          aggregateData.tid![row] = cols[3].longValues![row] as number;
          aggregateData.columns[2].data[row] =
              cols[4].longValues![row] as number;
          aggregateData.columns[3].data[row] =
              cols[5].longValues![row] as number;
          aggregateData.columns[4].data[row] =
              cols[6].longValues![row] as number;
        }
        globals.publish('AggregateCpuData', aggregateData);
      });
    });
  }
}
