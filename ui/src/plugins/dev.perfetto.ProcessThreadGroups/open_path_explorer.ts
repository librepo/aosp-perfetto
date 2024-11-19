// Copyright 2024 The ChromiumOS Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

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

import m from 'mithril';
import {time, Time} from '../../base/time';
import {colorForFtrace} from '../../public/lib/colorizer';
import {DetailsShell} from '../../widgets/details_shell';
import {
  MultiSelectDiff,
  Option as MultiSelectOption,
  PopupMultiSelect,
} from '../../widgets/multiselect';
import {PopupPosition} from '../../widgets/popup';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {Engine} from '../../trace_processor/engine';
import {LONG, NUM, STR} from '../../trace_processor/query_result';
import {AsyncLimiter} from '../../base/async_limiter';
import {Monitor} from '../../base/monitor';
import {Button} from '../../widgets/button';
import {VirtualTable, VirtualTableRow} from '../../widgets/virtual_table';
import {Store} from '../../base/store';
import {Trace} from '../../public/trace';

const ROW_H = 20;

export interface DoSysOpenEvent {
  id: number;
  ts: time;
  tid: number;
  thread: string;
  process: string;
  args: string;
}

interface EventFilter {
  excludeList: string[];
}

interface OpenPathExplorerAttrs {
  cache: OpenPathExplorerCache;
  filterStore: Store<EventFilter>;
  trace: Trace;
}

interface OpenPathPanelData {
  events: DoSysOpenEvent[];
  offset: number;
  numEvents: number; // Number of events in the visible window
}

interface Pagination {
  offset: number;
  count: number;
}

interface DoSysOpenStat {
  tid: number;
  count: number;
}

export interface OpenPathExplorerCache {
  state: 'blank' | 'loading' | 'valid';
  counters: DoSysOpenStat[];
}

async function getDoSysOpenCounters(engine: Engine): Promise<DoSysOpenStat[]> {
  const result = await engine.query(`
    select
      tid,
      count(1) as cnt
    from ftrace_event join thread using (utid)
    where ftrace_event.name == "do_sys_open"
    group by tid
    order by cnt desc
  `);
  const counters: DoSysOpenStat[] = [];
  const it = result.iter({tid: NUM, cnt: NUM});
  for (let row = 0; it.valid(); it.next(), row++) {
    counters.push({tid: it.tid, count: it.cnt});
  }
  return counters;
}

export class OpenPathExplorer
  implements m.ClassComponent<OpenPathExplorerAttrs>
{
  private pagination: Pagination = {
    offset: 0,
    count: 0,
  };
  private readonly monitor: Monitor;
  private readonly queryLimiter = new AsyncLimiter();

  // A cache of the data we have most recently loaded from our store
  private data?: OpenPathPanelData;

  constructor({attrs}: m.CVnode<OpenPathExplorerAttrs>) {
    this.monitor = new Monitor([
      () => attrs.trace.timeline.visibleWindow.toTimeSpan().start,
      () => attrs.trace.timeline.visibleWindow.toTimeSpan().end,
      () => attrs.filterStore.state,
    ]);

    if (attrs.cache.state === 'blank') {
      getDoSysOpenCounters(attrs.trace.engine)
        .then((counters) => {
          attrs.cache.counters = counters;
          attrs.cache.state = 'valid';
        })
        .catch(() => {
          attrs.cache.state = 'blank';
        });
      attrs.cache.state = 'loading';
    }
  }

  view({attrs}: m.CVnode<OpenPathExplorerAttrs>) {
    this.monitor.ifStateChanged(() => {
      this.reloadData(attrs);
    });

    return m(
      DetailsShell,
      {
        title: this.renderTitle(),
        buttons: this.renderFilterPanel(attrs),
        fillParent: true,
      },
      m(VirtualTable, {
        className: 'pf-do_sys_open-explorer',
        columns: [
          {header: 'ID', width: '5em'},
          {header: 'Timestamp', width: '13em'},
          {header: 'tid', width: '24em'},
          {header: 'thread', width: '24em'},
          {header: 'process', width: '24em'},
          {header: 'Args', width: '200em'},
        ],
        firstRowOffset: this.data?.offset ?? 0,
        numRows: this.data?.numEvents ?? 0,
        rowHeight: ROW_H,
        rows: this.renderData(),
        onReload: (offset, count) => {
          this.pagination = {offset, count};
          this.reloadData(attrs);
        },
        onRowHover: (id) => {
          const event = this.data?.events.find((event) => event.id === id);
          if (event) {
            attrs.trace.timeline.hoverCursorTimestamp = event.ts;
          }
        },
        onRowOut: () => {
          attrs.trace.timeline.hoverCursorTimestamp = undefined;
        },
      }),
    );
  }

  private reloadData(attrs: OpenPathExplorerAttrs): void {
    this.queryLimiter.schedule(async () => {
      this.data = await lookupDoSysOpenEvents(
        attrs.trace,
        this.pagination.offset,
        this.pagination.count,
        attrs.filterStore.state,
      );
      attrs.trace.scheduleFullRedraw();
    });
  }

  private renderData(): VirtualTableRow[] {
    if (!this.data) {
      return [];
    }

    return this.data.events.map((event) => {
      const {id, ts, tid, thread, process, args} = event;
      const timestamp = m(Timestamp, {ts});
      const color = colorForFtrace(tid.toString()).base.cssString;

      return {
        id,
        cells: [
          id,
          timestamp,
          m(
            '.pf-do-sys-open-namebox',
            m('.pf-do-sys-open-colorbox', {style: {background: color}}),
            tid,
          ),
          thread,
          process,
          args,
        ],
      };
    });
  }

  private renderTitle() {
    if (this.data) {
      const {numEvents} = this.data;
      return `DoSysOpen Events (${numEvents})`;
    } else {
      return 'DoSysOpen Events';
    }
  }

  private renderFilterPanel(attrs: OpenPathExplorerAttrs) {
    if (attrs.cache.state !== 'valid') {
      return m(Button, {
        label: 'Filter',
        disabled: true,
        loading: true,
      });
    }

    const excludeList = attrs.filterStore.state.excludeList;
    const options: MultiSelectOption[] = attrs.cache.counters.map(
      ({tid, count}) => {
        return {
          id: tid.toString(),
          name: `Thread${tid} (${count})`,
          checked: !excludeList.some(
            (included: string) => included === tid.toString(),
          ),
        };
      },
    );

    return m(PopupMultiSelect, {
      label: 'Filter',
      icon: 'filter_list_alt',
      popupPosition: PopupPosition.Top,
      options,
      onChange: (diffs: MultiSelectDiff[]) => {
        const newList = new Set<string>(excludeList);
        diffs.forEach(({checked, id}) => {
          if (checked) {
            newList.delete(id);
          } else {
            newList.add(id);
          }
        });
        attrs.filterStore.edit((draft) => {
          draft.excludeList = Array.from(newList);
        });
      },
    });
  }
}

async function lookupDoSysOpenEvents(
  trace: Trace,
  offset: number,
  count: number,
  filter: EventFilter,
): Promise<OpenPathPanelData> {
  const {start, end} = trace.timeline.visibleWindow.toTimeSpan();

  const excludeList = filter.excludeList;
  const excludeListSql = excludeList.map((s) => `'${s}'`).join(',');

  // TODO: This query can be slow when traces are huge.
  // The number of events is only used for correctly sizing the panel's
  // scroll container so that the scrollbar works as if the panel were fully
  // populated.
  // Perhaps we could work out some UX that doesn't need this.
  let queryRes = await trace.engine.query(`
    select count(ftrace_event.id) as numEvents
    from ftrace_event join thread using (utid)
    where
      ftrace_event.name == "do_sys_open" and
      thread.tid not in (${excludeListSql}) and
      ts >= ${start} and ts <= ${end}
    `);
  const {numEvents} = queryRes.firstRow({numEvents: NUM});

  queryRes = await trace.engine.query(`
        select
        ftrace_event.id as id,
        ftrace_event.ts as ts,
        thread.tid as tid,
        thread.name as thread,
        process.name as process,
        to_ftrace(ftrace_event.id) as args
        from ftrace_event
        join thread using (utid)
        left join process on thread.upid = process.upid
        where
        tid not in (${excludeListSql}) and
        ftrace_event.name = "do_sys_open" and
        ts >= ${start} and ts <= ${end}
        order by ts
        limit ${count} offset ${offset};`);

  const events: DoSysOpenEvent[] = [];
  const it = queryRes.iter({
    id: NUM,
    ts: LONG,
    tid: NUM,
    thread: STR,
    process: STR,
    args: STR,
  });
  for (let row = 0; it.valid(); it.next(), row++) {
    events.push({
      id: it.id,
      ts: Time.fromRaw(it.ts),
      tid: it.tid,
      thread: it.thread,
      process: it.process,
      args: it.args,
    });
  }
  return {events, offset, numEvents};
}
