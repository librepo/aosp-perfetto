// Copyright (C) 2019 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import * as m from 'mithril';

import {Actions} from '../common/actions';
import {timeToCode} from '../common/time';

import {globals} from './globals';
import {Panel, PanelSize} from './panel';

interface HeapDumpDetailsPanelAttrs {}

export class HeapDumpDetailsPanel extends Panel<HeapDumpDetailsPanelAttrs> {
  private ts = 0;
  private pid = 0;

  view() {
    const heapDumpInfo = globals.heapDumpDetails;
    if (heapDumpInfo && heapDumpInfo.ts && heapDumpInfo.allocated &&
        heapDumpInfo.allocatedNotFreed && heapDumpInfo.tsNs &&
        heapDumpInfo.pid) {
      this.ts = heapDumpInfo.tsNs;
      this.pid = heapDumpInfo.pid;
      return m(
          '.details-panel',
          m('.details-panel-heading', `Heap Profile Details:`),
          m(
              '.details-table',
              [m('table',
                 [
                   m('tr',
                     m('th', `Snapshot time`),
                     m('td', `${timeToCode(heapDumpInfo.ts)}`)),
                   m('tr',
                     m('th', `Total allocated:`),
                     m('td',
                       `${heapDumpInfo.allocated.toLocaleString()} bytes`)),
                   m('tr',
                     m('th', `Allocated not freed:`),
                     m('td',
                       `${
                           heapDumpInfo.allocatedNotFreed
                               .toLocaleString()} bytes`)),
                 ])],
              ),
          m('.explanation',
            'Heap profile support is in beta. To explore a heap profile,',
            ' download and open it in ',
            m(`a[href='https://pprof.corp.google.com']`, 'pprof'),
            ' (Googlers only) or ',
            m(`a[href='https://www.speedscope.app']`, 'Speedscope'),
            '.'),
          m('button',
            {
              onclick: () => {
                this.downloadPprof();
              }
            },
            m('i.material-icons', 'file_download'),
            'Download profile'),
      );
    } else {
      return m(
          '.details-panel',
          m('.details-panel-heading', `Heap Snapshot Details:`));
    }
  }

  downloadPprof() {
    const engine = Object.values(globals.state.engines)[0];
    if (!engine) return;
    const src = engine.source;
    // TODO(tneda): add second timestamp
    globals.dispatch(
        Actions.convertTraceToPprof({pid: this.pid, ts1: this.ts, src}));
  }

  renderCanvas(ctx: CanvasRenderingContext2D, size: PanelSize) {
    const depthIndex = 3;
    const accSizeIndex = 6;
    // const selfSize = 5;
    const parentIndex = 2; 
    const mockupData = [ /* without name */
      /*id, upid, parent_id,  depth,  count,  self_size,  total_size */
      [0,   100,   -1,         0,      1,      0,          11],
      [1,   100,   -1,         0,      1,      0,          13],
      [2,   100,   0,          1,      1,      0,          8],
      [3,   100,   0,          1,      1,      3,          3],
      [4,   100,   1,          1,      1,      10,         10],
      [5,   100,   1,          1,      1,      3,          3],
      [6,   100,   2,          2,      1,      4,          6],
      [7,   100,   2,          2,      1,      2,          2],
      [8,   100,   6,          3,      1,      2,          2],
    ];

    const colors = [
      'yellow',
      'blue',
      'green',
      'pink',
      'orange',
      'black',
      'red',
      'grey',
      'purple'
    ];

    let totalSize = 0;
    for (let i = 0; i < mockupData.length; i++) {
      const element = mockupData[i];
      if (element[parentIndex] !== -1) {
        break;
      }
      totalSize += element[accSizeIndex];
    }

    const fixedWidth = size.width / 2;
    const fixedHeight = 10;
    const nodesWidth = new Map<number, number>();
    const nodesStartX = new Map<number, number>();
    const zeroPosition = size.width / 2;
    let x = zeroPosition;
    let y = 0;
    let previousParent = -1;
    nodesWidth.set(-1, fixedWidth);
    nodesStartX.set(-1, zeroPosition);

    ctx.fillStyle = '#3c4b5d';
    ctx.fillRect(size.width / 2, 10, 1, size.height - 10);
    
    mockupData.forEach(data => {
      if (previousParent !== data[parentIndex]) {
        x = nodesStartX.get(data[parentIndex])!;
        previousParent = data[parentIndex];
      }
      ctx.fillStyle = colors[data[0]];
      const parent = data[parentIndex];
      const parentSize = 
        parent === -1 ? totalSize : (mockupData[parent][accSizeIndex]);
      const width = data[accSizeIndex] / parentSize * nodesWidth.get(parent)!;
      nodesWidth.set(data[0], width);
      y = fixedHeight * data[depthIndex];
      console.log(`(x, y) = (${x}, ${y})`);
      ctx.fillRect(x, y, width, fixedHeight);
      nodesStartX.set(data[0], x);
      x += width; 
    });
  }
}
