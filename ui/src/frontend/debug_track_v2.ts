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
import {ColumnType} from 'src/common/query_result';

import {Actions, DEBUG_SLICE_TRACK_KIND} from '../common/actions';
import {EngineProxy} from '../common/engine';
import {Selection} from '../common/state';
import {OnSliceClickArgs} from './base_slice_track';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';

import {globals} from './globals';
import {NamedSliceTrack, NamedSliceTrackTypes} from './named_slice_track';
import {NewTrackArgs} from './track';
import {TrackButton, TrackButtonAttrs} from './track_panel';
import {trackRegistry} from './track_registry';
import {dict, renderDict, value, Value} from './value';
import {Button} from './widgets/button';
import {Select} from './widgets/select';
import {TextInput} from './widgets/text_input';

const ARG_PREFIX = 'arg_';
const INPUT_FIELD_ID = 'add_debug_track_menu_name';

export function uuidToViewName(uuid: string): string {
  return `view_${uuid.split('-').join('_')}`;
}

interface AddDebugTrackMenuAttrs {
  sqlViewName: string;
  columns: string[];
  engine: EngineProxy;
}

export class AddDebugTrackMenu implements
    m.ClassComponent<AddDebugTrackMenuAttrs> {
  view(vnode: m.Vnode<AddDebugTrackMenuAttrs>) {
    const optionId = (name: string) => `add_debug_track_menu_option_${name}`;
    const chooseDefaultOption = (name: string) => {
      for (const column of vnode.attrs.columns) {
        if (column === name) return column;
      }
      for (const column of vnode.attrs.columns) {
        if (column.endsWith(`_${name}`)) return column;
      }
      return undefined;
    };
    const renderSelect = (name: string) => {
      const defaultOption = chooseDefaultOption(name);
      const options = [];
      for (const column of vnode.attrs.columns) {
        options.push(
            m('option',
              {selected: defaultOption === column ? true : undefined},
              column));
      }
      return m('div', name, m(Select, {id: optionId(name)}, options));
    };
    const getSelectValue = (name: string) =>
        (document.getElementById(optionId(name)) as HTMLSelectElement).value;
    return [
      m(
          'div',
          'Name',
          m(TextInput, {
            id: INPUT_FIELD_ID,
            onkeydown: (e: KeyboardEvent) => {
              // Allow Esc to close popup.
              if (e.key === 'Escape') return;
              e.stopPropagation();
            },
          }),
          ),
      renderSelect('ts'),
      renderSelect('dur'),
      renderSelect('name'),
      m(Button, {
        label: 'Show',
        onclick: () => {
          const name =
              (document.getElementById(INPUT_FIELD_ID) as HTMLInputElement)
                  .value;
          addDebugTrack(
              vnode.attrs.engine,
              vnode.attrs.sqlViewName,
              name,
              {
                ts: getSelectValue('ts'),
                dur: getSelectValue('dur'),
                name: getSelectValue('name'),
              },
              vnode.attrs.columns);
        },
      }),
    ];
  }
}

// Names of the columns of the underlying view to be used as ts / dur / name.
export interface SliceColumns {
  ts: string;
  dur: string;
  name: string;
}

export interface DebugTrackV2Config {
  sqlTableName: string;
  columns: SliceColumns;
}

interface DebugTrackV2Types extends NamedSliceTrackTypes {
  config: DebugTrackV2Config;
}

class DebugTrackV2 extends NamedSliceTrack<DebugTrackV2Types> {
  static readonly kind = DEBUG_SLICE_TRACK_KIND;

  static create(args: NewTrackArgs) {
    return new DebugTrackV2(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string): Promise<void> {
    await this.engine.query(`
      create view ${tableName} as
      select
        id,
        ts,
        dur,
        name,
        depth
      from ${this.config.sqlTableName}
    `);
  }

  isSelectionHandled(selection: Selection) {
    if (selection.kind !== 'DEBUG_SLICE') {
      return false;
    }
    return selection.sqlTableName === this.config.sqlTableName;
  }

  onSliceClick(args: OnSliceClickArgs<DebugTrackV2Types['slice']>) {
    globals.dispatch(Actions.selectDebugSlice({
      id: args.slice.id,
      sqlTableName: this.config.sqlTableName,
      startS: args.slice.startS,
      durationS: args.slice.durationS,
      trackId: this.trackId,
    }));
  }

  getTrackShellButtons(): Array<m.Vnode<TrackButtonAttrs>> {
    return [m(TrackButton, {
      action: () => {
        globals.dispatch(Actions.removeDebugTrack({trackId: this.trackId}));
      },
      i: 'close',
      tooltip: 'Close',
      showButton: true,
    })];
  }
}
trackRegistry.register(DebugTrackV2);

let debugTrackCount = 0;

async function addDebugTrack(
    engine: EngineProxy,
    sqlViewName: string,
    trackName: string,
    sliceColumns: SliceColumns,
    argColumns: string[]) {
  // QueryResultTab has successfully created a view corresponding to |uuid|.
  // To prepare displaying it as a track, we materialize it and compute depths.
  const debugTrackId = ++debugTrackCount;
  const sqlTableName = `materialized_${debugTrackId}_${sqlViewName}`;
  await engine.query(` 
      create table ${sqlTableName} as
      select
        row_number() over () as id,
        ${sliceColumns.ts} as ts,
        ${sliceColumns.dur} as dur,
        ${sliceColumns.name} as name,
        experimental_layout(${sliceColumns.ts}, ${sliceColumns.dur}) over (
          order by ${sliceColumns.ts}
          rows between unbounded preceding and current row
        ) as depth
        ${argColumns.length > 0 ? ',' : ''}
        ${argColumns.map((c) => `${c} as ${ARG_PREFIX}${c}`).join(',')}
      from ${sqlViewName}
      order by ts;`);

  globals.dispatch(Actions.addDebugTrack({
    engineId: engine.getEngineId(),
    name: trackName.trim() || `Debug Track ${debugTrackId}`,
    config: {
      sqlTableName,
      columns: sliceColumns,
    },
  }));
}

interface DebugSliceDetalsTabConfig {
  sqlTableName: string;
  id: number;
}

function SqlValueToString(val: ColumnType) {
  if (val instanceof Uint8Array) {
    return `<blob length=${val.length}>`;
  }
  if (val === null) {
    return 'NULL';
  }
  return val.toString();
}

export class DebugSliceDetailsTab extends BottomTab<DebugSliceDetalsTabConfig> {
  static readonly kind = 'org.perfetto.DebugSliceDetailsTab';

  data: {[key: string]: ColumnType}|undefined;

  static create(args: NewBottomTabArgs): DebugSliceDetailsTab {
    return new DebugSliceDetailsTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.engine
        .query(`select * from ${this.config.sqlTableName} where id = ${
            this.config.id}`)
        .then((queryResult) => {
          this.data = queryResult.firstRow({});
          globals.rafScheduler.scheduleFullRedraw();
        });
  }

  viewTab() {
    if (this.data === undefined) {
      return m('h2', 'Loading');
    }
    const result: {[key: string]: Value} = {};
    result['Debug Slice Id'] =
        value(`${this.config.sqlTableName}[${this.config.id}]`);
    for (const key of Object.keys(this.data)) {
      if (key.startsWith(ARG_PREFIX)) {
        result[key.substr(ARG_PREFIX.length)] =
            value(SqlValueToString(this.data[key]));
      }
    }
    return m(
        'div.details-panel',
        m('header.overview', m('span', 'Debug Slice')),
        renderDict(dict(result)));
  }

  getTitle(): string {
    return `Current Selection`;
  }

  isLoading() {
    return this.data === undefined;
  }

  renderTabCanvas() {
    return;
  }
}

bottomTabRegistry.register(DebugSliceDetailsTab);
