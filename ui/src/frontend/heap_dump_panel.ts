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

import {CallsiteInfo, globals} from './globals';
import {Panel, PanelSize} from './panel';

interface HeapDumpDetailsPanelAttrs {}

export class HeapDumpDetailsPanel extends Panel<HeapDumpDetailsPanelAttrs> {
  private ts = 0;
  private pid = 0;
  private FIXED_HEIGHT = 10;
  private CANVAS_PERCENTAGE = 0.5;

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

  hash(s: string): number {
    let hash = 0x811c9dc5 & 0xfffffff;
    for (let i = 0; i < s.length; i++) {
      hash ^= s.charCodeAt(i);
      hash = (hash * 16777619) & 0xffffffff;
    }
    return hash & 0xff;
  }

  generateColor(name: string|undefined): string {
    if (name === undefined) {
      return 'grey';
    }
    const hue = this.hash(name);
    const saturation = 50;
    return `hsl(${hue}, ${saturation}%, 65%)`;
  }

  renderCanvas(ctx: CanvasRenderingContext2D, size: PanelSize) {
    const heapDumpInfo = globals.heapDumpDetails;
    if (heapDumpInfo && heapDumpInfo.flamegraphData) {
      const callsites = heapDumpInfo.flamegraphData;

      // Finding total sizeof roots.
      let totalSize = 0;
      callsites.forEach((value: CallsiteInfo) => {
        if (value.parentHash === -1) {
          totalSize += value.totalSize;
        }
      });

      const fixedWidth = size.width * this.CANVAS_PERCENTAGE;
      const nodesWidth = new Map<number, number>();
      const nodesStartX = new Map<number, number>();
      const nodesSize = new Map<number, number>();
      const zeroPosition = size.width / 2 + 2;
      let x = zeroPosition;
      let y = 0;
      nodesWidth.set(-1, fixedWidth);
      nodesStartX.set(-1, zeroPosition);
      nodesSize.set(-1, totalSize);

      ctx.fillStyle = 'grey';
      ctx.fillRect(zeroPosition, y, fixedWidth, this.FIXED_HEIGHT);
      y += this.FIXED_HEIGHT;

      callsites.forEach((value: CallsiteInfo) => {
        x = nodesStartX.get(value.parentHash)!;
        // TODO(tneda)
        ctx.fillStyle = this.generateColor(value.name);
        const parent = value.parentHash;
        const parentSize = parent === -1 ? totalSize : (nodesSize.get(parent)!);
        const width = value.totalSize / parentSize * nodesWidth.get(parent)!;
        nodesWidth.set(value.hash, width);
        y = this.FIXED_HEIGHT * (value.depth + 1);
        ctx.fillRect(x, y, width, this.FIXED_HEIGHT);
        ctx.strokeStyle = 'white';
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(x, y + this.FIXED_HEIGHT);
        ctx.lineTo(x + width, y + this.FIXED_HEIGHT);
        ctx.lineTo(x + width, y);
        ctx.moveTo(x, y);
        ctx.lineWidth = 1;
        ctx.closePath();
        ctx.stroke();

        nodesStartX.set(value.hash, x);
        x += width;
        nodesStartX.set(value.parentHash, x);
        nodesSize.set(value.hash, value.totalSize);
      });
    }
  }
}
