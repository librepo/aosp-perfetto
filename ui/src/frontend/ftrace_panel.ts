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

import * as m from 'mithril';

import {assertExists} from '../base/logging';
import {Actions} from '../common/actions';
import {formatTimestamp} from '../common/time';

// import {SELECTED_LOG_ROWS_COLOR} from './css_constants';
import {FTracePanelData, globals} from './globals';
import {LOG_PRIORITIES} from './logs_filters';
import {Panel} from './panel';

const ROW_H = 20;
const PAGE_SIZE = 50;

export class FTracePanel extends Panel<{}> {
  private scrollContainer?: HTMLElement;
  private entries?: FTracePanelData;

  private visibleRowOffset = 0;
  private visibleRowCount = 0;
  private page = 0;
  private pageCount = 0;

  recomputeVisibleRowsAndUpdate() {
    const scrollContainer = assertExists(this.scrollContainer);

    const prevPage = this.page;
    const prevPageCount = this.pageCount;

    this.visibleRowOffset = Math.floor(scrollContainer.scrollTop / ROW_H);
    this.visibleRowCount = Math.ceil(scrollContainer.clientHeight / ROW_H);

    // Work out which "page" we're on
    this.page = Math.floor(this.visibleRowOffset / PAGE_SIZE) - 1;
    this.pageCount = Math.ceil(this.visibleRowCount / PAGE_SIZE) + 2;

    // Add a page either side - as a bit of a buffer so we see less white space
    this.page += 1;
    this.pageCount += 2;

    if (this.page !== prevPage || this.pageCount !== prevPageCount) {
      globals.dispatch(Actions.updateFtracePagination({
        offset: Math.max(0, this.page * PAGE_SIZE),
        count: this.pageCount * PAGE_SIZE,
      }));
    }
  }

  oncreate({dom}: m.CVnodeDOM) {
    this.scrollContainer = assertExists(
        dom.parentElement!.parentElement!.parentElement as HTMLElement);
    this.scrollContainer.addEventListener(
        'scroll', this.onScroll.bind(this), {passive: true});
    this.entries = globals.ftracePanelData;
    this.recomputeVisibleRowsAndUpdate();
  }

  onbeforeupdate(_: m.CVnodeDOM) {
    this.entries = globals.ftracePanelData;
    this.recomputeVisibleRowsAndUpdate();
  }

  onScroll() {
    console.log('Scrolling...');
    if (this.scrollContainer === undefined) return;
    this.recomputeVisibleRowsAndUpdate();
    globals.rafScheduler.scheduleFullRedraw();
  }

  onRowOver(ts: number) {
    globals.dispatch(Actions.setHoverCursorTimestamp({ts}));
  }

  onRowOut() {
    globals.dispatch(Actions.setHoverCursorTimestamp({ts: -1}));
  }

  private totalRows():
      {isStale: boolean, total: number, offset: number, count: number} {
    if (!this.entries) {
      return {isStale: false, total: 0, offset: 0, count: 0};
    }
    const {offset, numEvents, events} = this.entries;
    return {isStale: false, total: numEvents, count: events.length, offset};
  }

  view(_: m.CVnode<{}>) {
    const {isStale, total} = this.totalRows();

    // const hasProcessNames = this.entries &&
    //     this.entries.processName.filter((name) => name).length > 0;

    const rows: m.Children = [];
    rows.push(
        m(`.row`,
          m('.cell.row-header', 'ID'),
          m('.cell.row-header', 'Timestamp'),
          m('.cell.row-header', 'Name'),
          m('.cell.row-header', 'CPU'),
          m('.cell.row-header', 'UTID'),
          m('br')));
    if (this.entries) {
      const offset = this.entries.offset;
      for (let i = 0; i < this.entries.events.length; i++) {
        const priorityLetter = LOG_PRIORITIES[0][0];
        const prioClass = priorityLetter || '';
        const style: {top: string, backgroundColor?: string} = {
          // 1.5 is for the width of the header
          top: `${(offset + i + 1.0) * ROW_H}px`,
        };

        // if (this.entries.isHighlighted[i]) {
        //   style.backgroundColor = SELECTED_LOG_ROWS_COLOR;
        // }

        const {id, ts, name, cpu, utid} = this.entries.events[i];

        const timestamp =
            formatTimestamp(ts / 1e9 - globals.state.traceTime.startSec);

        rows.push(
            m(`.row.${prioClass}`,
              {
                'class': isStale ? 'stale' : '',
                style,
                'onmouseover': this.onRowOver.bind(this, ts / 1e9),
                'onmouseout': this.onRowOut.bind(this),
              },
              m('.cell', id),
              m('.cell', timestamp),
              m('.cell', name),
              m('.cell', cpu),
              m('.cell', utid),
              m('br')));
      }
    }

    const from = this.visibleRowOffset;
    const to = Math.min(total, this.visibleRowOffset + this.visibleRowCount);

    return m(
        '.ftrace-panel',
        m('header',
          {
            'class': isStale ? 'stale' : '',
          },
          [
            m('.ftrace-rows-label', `Ftrace rows [${from}, ${to}] / ${total}`),
          ]),
        m('.rows', {style: {height: `${total * ROW_H}px`}}, rows));
  }

  renderCanvas() {}
}
