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

import {range} from '../../base/array_utils';
import {comparingBy, SortDirection} from '../../base/comparison_utils';
import {PopupMenuButton, PopupMenuButtonAttrs} from '../popup_menu';

export interface ColumnDescriptor<T> {
  name: string;
  render: (row: T) => m.Child;
  contextMenu?: PopupMenuButtonAttrs;
}

export interface SortingInfo {
  name: string;
  isArgument: boolean;
  direction: SortDirection;
}

export class TableData<T> {
  data: T[];
  private _sortingInfo?: SortingInfo;
  permutation: number[];

  constructor(data: T[]) {
    this.data = data;
    this.permutation = range(data.length);
  }

  * iterateItems(): Generator<T> {
    for (const index of this.permutation) {
      yield this.data[index];
    }
  }

  items(): T[] {
    return [...this.iterateItems()];
  }

  resetOrder() {
    this.permutation = range(this.data.length);
    this._sortingInfo = undefined;
  }

  get sortingInfo(): SortingInfo|undefined {
    return this._sortingInfo;
  }

  reorder(info: SortingInfo, compareFn: (a: T, b: T) => number) {
    this._sortingInfo = info;
    this.permutation.sort(
        comparingBy((index: number) => this.data[index], compareFn));
  }
}

export interface TableAttrs<T> {
  data: TableData<T>;
  columns: ColumnDescriptor<T>[];
}

export class Table implements m.ClassComponent<TableAttrs<any>> {
  view(vnode: m.Vnode<TableAttrs<any>>): m.Child {
    const attrs = vnode.attrs;

    return m(
        'table.generic-table',
        m('thead',
          m('tr.header',
            attrs.columns.map(
                (column) =>
                    m('td',
                      column.name,
                      column.contextMenu === undefined ?
                          null :
                          m(PopupMenuButton, column.contextMenu))))),
        attrs.data.items().map(
            (row) =>
                m('tr',
                  attrs.columns.map((column) => m('td', column.render(row))))));
  }
}
