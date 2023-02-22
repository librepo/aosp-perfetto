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
import {drawDoubleHeadedArrow} from '../common/canvas_utils';
import {translateState} from '../common/thread_state';
import {timeToCode, toNs} from '../common/time';

import {globals, SliceDetails, ThreadDesc} from './globals';
import {PanelSize} from './panel';
import {scrollToTrackAndTs} from './scroll_helper';
import {SlicePanel} from './slice_panel';
import {Button} from './widgets/button';

export class SliceDetailsPanel extends SlicePanel {
  private readonly canvasWidth = 360;
  private readonly canvasHeight = 300;
  view() {
    const sliceInfo = globals.sliceDetails;
    if (sliceInfo.utid === undefined) return;
    const threadInfo = globals.threads.get(sliceInfo.utid);

    const [sliceHeader, sliceContent] =
        this.renderSliceDetails(sliceInfo, threadInfo);
    const [intHeader, intContent] = this.renderIntDetails(sliceInfo);

    // This guy is formatted as a 2x2 grid, so we need to populate the elements
    // row by row
    return m(
        '.slice-details-panel',
        sliceHeader,
        intHeader,
        sliceContent,
        intContent,
    );
  }

  private renderSliceDetails(sliceInfo: SliceDetails, threadInfo?: ThreadDesc) {
    return [
      m('h1', 'Slice Details'),
      this.renderDetails(sliceInfo, threadInfo),
    ];
  }

  private renderIntDetails(sliceInfo: SliceDetails) {
    if (this.hasInterruptDetails(sliceInfo)) {
      const style = {
        width: `${this.canvasWidth}px`,
        height: `${this.canvasHeight}px`,
      };
      return [
        m('h1', 'Scheduling Latency'),
        m('canvas[ref=canvas]', {style}),
      ];
    } else {
      // Return two empty divs when we don't have interrupt details, which
      // keeps the grid ordering happy. These divs will collapse to 0 width.
      return [m(''), m('')];
    }
  }

  private hasInterruptDetails({wakeupTs, wakerUtid}: SliceDetails) {
    return wakeupTs !== undefined && wakerUtid !== undefined;
  }

  private renderDetails(sliceInfo: SliceDetails, threadInfo?: ThreadDesc) {
    if (!threadInfo || sliceInfo.ts === undefined ||
        sliceInfo.dur === undefined) {
      return null;
    } else {
      const tableRows = [
        m('tr',
          m('th', `Process`),
          m('td', `${threadInfo.procName} [${threadInfo.pid}]`)),
        m(
            'tr',
            m('th', `Thread`),
            m(
                'td',
                `${threadInfo.threadName} [${threadInfo.tid}]`,
                m(Button, {
                  icon: 'call_made',
                  title: 'Go to thread',
                  minimal: true,
                  compact: true,
                  onclick: () => this.goToThread(),
                  classes: 'line-end-link',
                }),
                ),
            ),
        m('tr', m('th', `Cmdline`), m('td', threadInfo.cmdline)),
        m('tr', m('th', `Start time`), m('td', `${timeToCode(sliceInfo.ts)}`)),
        m('tr',
          m('th', `Duration`),
          m('td', this.computeDuration(sliceInfo.ts, sliceInfo.dur))),
        (sliceInfo.threadDur === undefined ||
         sliceInfo.threadTs === undefined) ?
            '' :
            m('tr',
              m('th', 'Thread duration'),
              m('td',
                this.computeDuration(sliceInfo.threadTs, sliceInfo.threadDur))),
        m('tr', m('th', `Prio`), m('td', `${sliceInfo.priority}`)),
        m('tr',
          m('th', `End State`),
          m('td', translateState(sliceInfo.endState))),
        m('tr',
          m('th', `Slice ID`),
          m('td', sliceInfo.id ? sliceInfo.id.toString() : 'Unknown')),
      ];

      for (const [key, value] of this.getProcessThreadDetails(sliceInfo)) {
        if (value !== undefined) {
          tableRows.push(m('tr', m('th', key), m('td', value)));
        }
      }

      return m('table', tableRows);
    }
  }

  goToThread() {
    const sliceInfo = globals.sliceDetails;
    if (sliceInfo.utid === undefined) return;
    const threadInfo = globals.threads.get(sliceInfo.utid);

    if (sliceInfo.id === undefined || sliceInfo.ts === undefined ||
        sliceInfo.dur === undefined || sliceInfo.cpu === undefined ||
        threadInfo === undefined) {
      return;
    }

    let trackId: string|number|undefined;
    for (const track of Object.values(globals.state.tracks)) {
      if (track.kind === 'ThreadStateTrack' &&
          (track.config as {utid: number}).utid === threadInfo.utid) {
        trackId = track.id;
      }
    }

    if (trackId && sliceInfo.threadStateId) {
      globals.makeSelection(Actions.selectThreadState({
        id: sliceInfo.threadStateId,
        trackId: trackId.toString(),
      }));

      scrollToTrackAndTs(
          trackId, toNs(sliceInfo.ts + globals.state.traceTime.startSec), true);
    }
  }

  oncreate(vnode: m.VnodeDOM) {
    this.onupdate(vnode);
  }

  onupdate({dom}: m.VnodeDOM) {
    if (!dom) return;
    const el = dom.querySelector('[ref=canvas]');
    if (!el) return;
    const canvasEl = el as HTMLCanvasElement;
    const ctx = canvasEl.getContext('2d')!;

    const scale = window.devicePixelRatio;
    canvasEl.width = Math.floor(this.canvasWidth * scale);
    canvasEl.height = Math.floor(this.canvasHeight * scale);
    ctx.scale(scale, scale);
    const size: PanelSize = {
      width: canvasEl.width,
      height: canvasEl.height,
    };
    ctx.clearRect(0, 0, ctx.canvas.width, ctx.canvas.height);
    this.renderLocalCanvas(ctx, size);
  }

  renderCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize) {}

  private renderLocalCanvas(ctx: CanvasRenderingContext2D, _size: PanelSize) {
    const details = globals.sliceDetails;
    // Show expanded details on the scheduling of the currently selected slice.
    if (details.wakeupTs && details.wakerUtid !== undefined) {
      const threadInfo = globals.threads.get(details.wakerUtid);
      // Draw diamond and vertical line.
      const startDraw = {x: 20, y: 20};
      ctx.beginPath();
      ctx.moveTo(startDraw.x, startDraw.y + 28);
      ctx.fillStyle = 'black';
      ctx.lineTo(startDraw.x + 6, startDraw.y + 20);
      ctx.lineTo(startDraw.x, startDraw.y + 12);
      ctx.lineTo(startDraw.x - 6, startDraw.y + 20);
      ctx.fill();
      ctx.closePath();
      ctx.fillRect(startDraw.x - 1, startDraw.y, 2, 100);

      // Wakeup explanation text.
      ctx.font = '13px Roboto Condensed';
      ctx.fillStyle = '#3c4b5d';
      if (threadInfo) {
        const displayText = `Wakeup @ ${
            timeToCode(
                details.wakeupTs - globals.state.traceTime.startSec)} on CPU ${
            details.wakerCpu} by`;
        const processText = `P: ${threadInfo.procName} [${threadInfo.pid}]`;
        const threadText = `T: ${threadInfo.threadName} [${threadInfo.tid}]`;
        ctx.fillText(displayText, startDraw.x + 20, startDraw.y + 20);
        ctx.fillText(processText, startDraw.x + 20, startDraw.y + 37);
        ctx.fillText(threadText, startDraw.x + 20, startDraw.y + 55);
      }

      // Draw latency arrow and explanation text.
      drawDoubleHeadedArrow(ctx, startDraw.x, startDraw.y + 80, 60, true);
      if (details.ts) {
        const displayLatency = `Scheduling latency: ${
            timeToCode(
                details.ts -
                (details.wakeupTs - globals.state.traceTime.startSec))}`;
        ctx.fillText(displayLatency, startDraw.x + 70, startDraw.y + 86);
        const explain1 =
            'This is the interval from when the task became eligible to run';
        const explain2 =
            '(e.g. because of notifying a wait queue it was suspended on) to';
        const explain3 = 'when it started running.';
        ctx.font = '10px Roboto Condensed';
        ctx.fillText(explain1, startDraw.x + 70, startDraw.y + 86 + 16);
        ctx.fillText(explain2, startDraw.x + 70, startDraw.y + 86 + 16 + 12);
        ctx.fillText(explain3, startDraw.x + 70, startDraw.y + 86 + 16 + 24);
      }
    }
  }
}
