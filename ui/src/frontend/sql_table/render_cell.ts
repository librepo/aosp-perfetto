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

import {sqliteString} from '../../base/string_utils';
import {Row, SqlValue} from '../../common/query_result';
import {formatTime, TPTime, tpTimeToString} from '../../common/time';
import {TPDuration} from '../../common/time';
import {Anchor} from '../anchor';
import {copyToClipboard} from '../clipboard';
import {Icons} from '../semantic_icons';
import {SliceRef} from '../sql/slice';
import {
  asSliceSqlId,
  asThreadStateSqlId,
  asTPTimestamp,
  asUtid
} from '../sql_types';
import {sqlValueToString} from '../sql_utils';
import {ThreadStateRef} from '../thread_state';
import {Err} from '../widgets/error';
import {MenuItem, PopupMenu2} from '../widgets/menu';

import {Column, columnSQLAlias, columnSQLExpression} from './column';
import {SqlTableState} from './state';
import {SliceIdColumn, ThreadStateIdColumn} from './table_description';

// This file is responsible for rendering a value in a given sell based on the
// column type.

function filterOptionMenuItem(
    label: string, filter: string, state: SqlTableState): m.Child {
  return m(MenuItem, {
    label,
    onclick: () => {
      state.addFilter(filter);
    },
  });
}

function getStandardFilters(
    c: Column, value: SqlValue, state: SqlTableState): m.Child[] {
  const column = columnSQLExpression(c);
  if (value === null) {
    return [
      filterOptionMenuItem('is null', `${column} is null`, state),
      filterOptionMenuItem('is not null', `${column} is not null`, state),
    ];
  }
  if (typeof value === 'string') {
    return [
      filterOptionMenuItem(
          'equals to', `${column} = ${sqliteString(value)}`, state),
      filterOptionMenuItem(
          'not equals to', `${column} != ${sqliteString(value)}`, state),
    ];
  }
  if (typeof value === 'bigint' || typeof value === 'number') {
    return [
      filterOptionMenuItem('equals to', `${column} = ${value}`, state),
      filterOptionMenuItem('not equals to', `${column} != ${value}`, state),
      filterOptionMenuItem('greater than', `${column} > ${value}`, state),
      filterOptionMenuItem(
          'greater or equals than', `${column} >= ${value}`, state),
      filterOptionMenuItem('less than', `${column} < ${value}`, state),
      filterOptionMenuItem(
          'less or equals than', `${column} <= ${value}`, state),
    ];
  }
  return [];
}

function displayValue(value: SqlValue): m.Child {
  if (value === null) {
    return m('i', 'NULL');
  }
  return sqlValueToString(value);
}

function displayTimestamp(value: TPTime): string;
function displayTimestamp(value: SqlValue): m.Child;
function displayTimestamp(value: SqlValue): m.Child {
  if (typeof value !== 'bigint') return displayValue(value);
  return formatTime(value);
}

function displayDuration(value: TPDuration): string;
function displayDuration(value: SqlValue): m.Child;
function displayDuration(value: SqlValue): m.Child {
  if (typeof value !== 'bigint') return displayValue(value);
  return tpTimeToString(value);
}

function display(column: Column, row: Row): m.Child {
  const value = row[columnSQLAlias(column)];

  // Handle all cases when we have non-trivial formatting.
  if (column.type === 'table_column') {
    const c = column.column;
    switch (c.type) {
      case 'timestamp':
        return displayTimestamp(value);
      case 'duration':
      case 'thread_duration':
        return displayDuration(value);
    }
  }

  return displayValue(value);
}

function copyMenuItem(label: string, value: string): m.Child {
  return m(MenuItem, {
    icon: Icons.Copy,
    label,
    onclick: () => {
      copyToClipboard(value);
    },
  });
}

function getContextMenuItems(
    column: Column, row: Row, state: SqlTableState): m.Child[] {
  const result: m.Child[] = [];
  const value = row[columnSQLAlias(column)];

  if (column.type === 'table_column') {
    const c = column.column;
    if (c.type === 'timestamp' && typeof value === 'bigint') {
      result.push(copyMenuItem('Copy raw timestamp', `${value}`));
      result.push(
          copyMenuItem('Copy formatted timestamp', displayTimestamp(value)));
    }
    if ((c.type === 'duration' || c.type === 'thread_duration') &&
        typeof value === 'bigint') {
      result.push(copyMenuItem('Copy raw duration', `${value}`));
      result.push(
          copyMenuItem('Copy formatted duration', displayDuration(value)));
    }
  }
  if (typeof value === 'string') {
    result.push(copyMenuItem('Copy', value));
  }

  const filters = getStandardFilters(column, value, state);
  if (filters.length > 0) {
    result.push(
        m(MenuItem, {label: 'Add filter', icon: Icons.Filter}, ...filters));
  }

  return result;
}

function columnNotFoundError(type: string, name: string): m.Child {
  return m(Err, `${type} column ${name} not found`);
}

function wrongTypeError(type: string, name: string, value: SqlValue) {
  return m(
      Err,
      `Wrong type for ${type} column ${name}: bigint expected, ${
          typeof value} found`);
}

function renderSliceIdColumn(column: SliceIdColumn, row: Row): m.Children {
  const id = row[column.name];
  const ts = row[column.ts];
  const dur = row[column.dur] === null ? -1n : row[column.dur];
  const trackId = row[column.trackId];


  if (typeof id !== 'bigint') return sqlValueToString(id);
  if (ts === undefined) return columnNotFoundError('Timestamp', column.ts);
  if (typeof ts !== 'bigint') return wrongTypeError('timestamp', column.ts, ts);
  if (dur === undefined) return columnNotFoundError('Duration', column.dur);
  if (typeof dur !== 'bigint')
    return wrongTypeError('duration', column.dur, ts);
  if (trackId === undefined) return columnNotFoundError('Track id', trackId);
  if (typeof trackId !== 'bigint')
    return wrongTypeError('track id', column.trackId, trackId);

  return m(SliceRef, {
    id: asSliceSqlId(Number(id)),
    name: `${id}`,
    ts: asTPTimestamp(ts as bigint),
    dur: dur,
    sqlTrackId: Number(trackId),
    switchToCurrentSelectionTab: false,
  });
}

function renderThreadStateIdColumn(
    column: ThreadStateIdColumn, row: Row): m.Children {
  const id = row[column.name];
  const ts = row[column.ts];
  const dur = row[column.dur] === null ? -1n : row[column.dur];
  const utid = row[column.utid];

  const columnNotFoundError = (type: string, name: string) =>
      m(Err, `${type} column ${name} not found`);
  const wrongTypeError = (type: string, name: string, value: SqlValue) =>
      m(Err,
        `Wrong type for ${type} column ${name}: bigint expected, ${
            typeof value} found`);

  if (typeof id !== 'bigint') return sqlValueToString(id);
  if (ts === undefined) return columnNotFoundError('Timestamp', column.ts);
  if (typeof ts !== 'bigint') return wrongTypeError('timestamp', column.ts, ts);
  if (dur === undefined) return columnNotFoundError('Duration', column.dur);
  if (typeof dur !== 'bigint')
    return wrongTypeError('duration', column.dur, ts);
  if (utid === undefined) return columnNotFoundError('utid', utid);
  if (typeof utid !== 'bigint')
    return wrongTypeError('utid', column.utid, utid);

  return m(ThreadStateRef, {
    id: asThreadStateSqlId(Number(id)),
    ts: asTPTimestamp(ts),
    dur: dur,
    utid: asUtid(Number(utid)),
    name: `${id}`,
    switchToCurrentSelectionTab: false,
  });
}


export function renderCell(
    column: Column, row: Row, state: SqlTableState): m.Children {
  if (column.type === 'table_column' && column.column.type === 'slice_id') {
    return renderSliceIdColumn(column.column, row);
  }
  if (column.type === 'table_column' &&
      column.column.type === 'thread_state_id') {
    return renderThreadStateIdColumn(column.column, row);
  }
  const displayValue = display(column, row);
  const contextMenuItems: m.Child[] = getContextMenuItems(column, row, state);
  return m(
      PopupMenu2,
      {
        trigger: m(Anchor, displayValue),
      },
      ...contextMenuItems,
  );
}
