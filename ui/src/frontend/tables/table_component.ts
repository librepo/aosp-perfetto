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

import {PopupMenuButton} from '../popup_menu';

import {AttributeModalHolder} from './attribute_modal_holder';
import {ColumnDescriptor, TableData} from './types';

interface TableComponentAttrs<T> {
  data: TableData<T>;
  columns: ColumnDescriptor<T>[];
  attrsModalHolder: AttributeModalHolder;
}

export class TableComponent implements
    m.ClassComponent<TableComponentAttrs<any>> {
  view(vnode: m.Vnode<TableComponentAttrs<any>>): m.Child {
    const attrs = vnode.attrs;

    vnode.attrs.attrsModalHolder.update();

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
        attrs.data.data.map(
            (row) =>
                m('tr',
                  attrs.columns.map((column) => m('td', column.render(row))))));
  }
}
