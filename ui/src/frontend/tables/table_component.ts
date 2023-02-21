// Copyright (C) 2023 The Android Open Source Project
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

import {SortDirection} from '../../base/comparison_utils';
import {menuItem, PopupMenuButton, PopupMenuItem} from '../popup_menu';

export interface ColumnDescriptor<T = {}> {
  name: string;
  subtitle?: string;
  render: (row: T) => m.Children;
  sortKey?: (row: T) => any;
  contextMenu?: PopupMenuItem[];
}

interface SortInstruction {
  column: string;
  direction: SortDirection;
}

export class TableState {
  sort: SortInstruction[];
  hiddenColumns: Set<string>;

  constructor() {
    this.sort = [];
    this.hiddenColumns = new Set;
  }

  isSortedBy(column: string, direction: SortDirection): boolean {
    if (this.sort.length === 0) {
      return false;
    }
    return this.sort[0].column === column &&
        this.sort[0].direction === direction;
  }
}

export interface TableComponentAttrs<T> {
  data: T[];
  columns: ColumnDescriptor<T>[];
  state: TableState;
  tableClass?: string;
}

function getContextMenu(
    column: ColumnDescriptor, state: TableState): PopupMenuItem[] {
  const result: PopupMenuItem[] = [];
  if (column.sortKey !== undefined) {
    const asc = state.isSortedBy(column.name, 'ASC');
    const desc = state.isSortedBy(column.name, 'DESC');
    if (!asc) {
      result.push(menuItem('Sort (ancending)', () => {}));
    }
    if (!desc) {
      result.push(menuItem('Sort (descending)', () => {}));
    }
    if (asc || desc) {
      result.push(menuItem('Remove sorting', () => {}));
    }
  }

  for (const item of column.contextMenu || []) {
    result.push(item);
  }
  return result;
}

function renderColumnHeader(
    column: ColumnDescriptor, state: TableState): m.Child {
  if (state.hiddenColumns.has(column.name) === true) {
    return null;
  }
  const menu = getContextMenu(column, state);
  const elements: m.Child[] = [
    column.name,
    menu.length === 0 ? null : m(PopupMenuButton, {
      icon: 'arrow_drop_down',
      items: menu,
    }),
  ];
  if (column.subtitle !== undefined) {
    elements.push(m('br'));
    elements.push(m('i', column.subtitle));
  }
  return m('td', ...elements);
}

export class TableComponent implements
    m.ClassComponent<TableComponentAttrs<any>> {
  private attrs: TableComponentAttrs<any>;

  constructor(vnode: m.Vnode<TableComponentAttrs<any>>) {
    this.attrs = vnode.attrs;
  }

  private renderRow(row: {}): m.Child {
    return m(
        'tr', this.attrs.columns.map((column) => m('td', column.render(row))));
  }

  view(vnode: m.Vnode<TableComponentAttrs<any>>): m.Child {
    const attrs = vnode.attrs;

    return m(
        `table.${
            attrs.tableClass === undefined ? 'generic-table' :
                                             attrs.tableClass}`,
        m('thead',
          m('tr.header',
            attrs.columns.map(
                (column) => renderColumnHeader(column, this.attrs.state)))),
        attrs.data.map((row) => this.renderRow(row)));
  }
}
