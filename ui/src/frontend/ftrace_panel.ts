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

import m from 'mithril';

import {time, Time} from '../base/time';
import {Actions} from '../common/actions';
import {colorForString} from '../common/colorizer';
import {StringListPatch} from '../common/state';
import {DetailsShell} from '../widgets/details_shell';
import {
  MultiSelectDiff,
  Option as MultiSelectOption,
  PopupMultiSelect,
} from '../widgets/multiselect';
import {PopupPosition} from '../widgets/popup';
import {VirtualScrollContainer} from '../widgets/virtual_scroll_container';

import {FtracePanelData, globals} from './globals';
import {Timestamp} from './widgets/timestamp';

const ROW_H = 20;
const MARGIN_ROWS = 16;  // Affects the likelihood of seeing missing rows
const BUFFER_ROWS = 64;  // Affects how often we must update

interface Window {
  start: number;
  end: number;
}

function pad(window: Window, padding: number, max: number): Window {
  return {
    start: Math.max(window.start - padding, 0),
    end: Math.min(window.end + padding, max),
  };
}

// Given a scrolling container, work out the window of rows we would like to
// see given some margin factor.
function calcDesiredRows(
    scrollContainer: HTMLElement, rowHeight: number, margin: number): Window {
  const scrollBottom = scrollContainer.clientHeight + scrollContainer.scrollTop;
  const totalRows = Math.floor(scrollContainer.scrollHeight / rowHeight);

  const visibleRows = {
    start: Math.floor(scrollContainer.scrollTop / rowHeight),
    end: Math.ceil(scrollBottom / rowHeight),
  };

  return pad(visibleRows, margin, totalRows);
}

export class FtracePanel implements m.ClassComponent {
  private rowOffset: number = 0;
  private rowCount: number = 0;

  view(_: m.CVnode<{}>) {
    const data = globals.ftracePanelData;
    const offset = data?.offset ?? 0;
    const numEvents = data?.numEvents ?? 0;

    return m(
        DetailsShell,
        {
          title: this.renderTitle(),
          buttons: this.renderFilterPanel(),
        },
        m(
            VirtualScrollContainer,
            {
              extraClasses: 'ftrace-panel',
              header: this.renderHeader(),
              offset: offset * ROW_H,
              height: numEvents * ROW_H,
              onScroll: this.onScroll,
            },
            data && this.renderRows(data),
            ),
    );
  }

  private recomputeVisibleRowsAndUpdate(scrollContainer: HTMLElement) {
    const desiredRows = calcDesiredRows(scrollContainer, ROW_H, MARGIN_ROWS);
    const totalRows = Math.floor(scrollContainer.scrollHeight / ROW_H);

    if (desiredRows.start < this.rowOffset ||
        desiredRows.end > this.rowOffset + this.rowCount) {
      // We need to do an update
      const padded = pad(desiredRows, BUFFER_ROWS, totalRows);

      const offset = 2 * Math.floor(padded.start / 2);
      const count = padded.end - padded.start;

      globals.dispatch(Actions.updateFtracePagination({offset, count}));

      this.rowOffset = offset;
      this.rowCount = count;
    }
  }

  onremove(_: m.CVnodeDOM) {
    globals.dispatch(Actions.updateFtracePagination({
      offset: 0,
      count: 0,
    }));
  }

  onScroll = (container: HTMLElement) => {
    this.recomputeVisibleRowsAndUpdate(container);
  };

  onRowOver(ts: time) {
    globals.dispatch(Actions.setHoverCursorTimestamp({ts}));
  }

  onRowOut() {
    globals.dispatch(Actions.setHoverCursorTimestamp({ts: Time.INVALID}));
  }

  private renderTitle() {
    if (globals.ftracePanelData) {
      const {numEvents} = globals.ftracePanelData;
      return `Ftrace Events (${numEvents})`;
    } else {
      return 'Ftrace Rows';
    }
  }

  private renderFilterPanel() {
    if (!globals.ftraceCounters) {
      return null;
    }

    const options: MultiSelectOption[] =
        globals.ftraceCounters.map(({name, count}) => {
          return {
            id: name,
            name: `${name} (${count})`,
            checked: !globals.state.ftraceFilter.excludedNames.some(
                (excluded: string) => excluded === name),
          };
        });

    return m(
        PopupMultiSelect,
        {
          label: 'Filter',
          minimal: true,
          icon: 'filter_list_alt',
          popupPosition: PopupPosition.Top,
          options,
          onChange: (diffs: MultiSelectDiff[]) => {
            const excludedNames: StringListPatch[] = diffs.map(
                ({id, checked}) => [checked ? 'remove' : 'add', id],
            );
            globals.dispatchMultiple([
              Actions.updateFtraceFilter({excludedNames}),
              Actions.requestTrackReload({}),
            ]);
          },
        },
    );
  }

  private renderHeader() {
    return m(
        `.row.sticky`,
        m('.cell.row-header', 'Timestamp'),
        m('.cell.row-header', 'Name'),
        m('.cell.row-header', 'CPU'),
        m('.cell.row-header', 'Process'),
        m('.cell.row-header', 'Args'),
    );
  }

  // Render all the rows including the first title row
  private renderRows(data: FtracePanelData) {
    const rows: m.Children = [];

    const {events} = data;
    for (let i = 0; i < events.length; i++) {
      const {ts, name, cpu, process, args} = events[i];

      const timestamp = m(Timestamp, {ts});

      const color = colorForString(name);
      const hsl = `hsl(
        ${color.h},
        ${color.s - 20}%,
        ${Math.min(color.l + 10, 60)}%
      )`;

      rows.push(m(
          `.row`,
          {
            onmouseover: this.onRowOver.bind(this, ts),
            onmouseout: this.onRowOut.bind(this),
          },
          m('.cell', timestamp),
          m('.cell', m('span.colour', {style: {background: hsl}}), name),
          m('.cell', cpu),
          m('.cell', process),
          m('.cell', args),
          ));
    }

    return rows;
  }
}
