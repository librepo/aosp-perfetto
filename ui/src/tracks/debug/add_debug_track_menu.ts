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

import {EngineProxy} from '../../common/engine';
import {globals} from '../../frontend/globals';
import {Button} from '../../frontend/widgets/button';
import {MenuItem, PopupMenu2} from '../../frontend/widgets/menu';
import {Select} from '../../frontend/widgets/select';
import {TextInput} from '../../frontend/widgets/text_input';
import {Tree, TreeNode} from '../../frontend/widgets/tree';

import {addDebugTrack, SliceColumns} from './slice_track';

export const ARG_PREFIX = 'arg_';

export function uuidToViewName(uuid: string): string {
  return `view_${uuid.split('-').join('_')}`;
}

interface AddDebugTrackMenuAttrs {
  sqlViewName: string;
  columns: string[];
  engine: EngineProxy;
}

function renderSelect(
    current: string,
    options: string[],
    onValueUpdated: (value: string) => void): m.Child {
  const optionVnodes: m.Child[] = [];
  for (const option of options) {
    optionVnodes.push(
        m('option',
          {
            selected: current === option ? true : undefined,
          },
          option));
  }
  return m(
      Select,
      {
        oninput: (e: Event) => {
          if (!e.target) return;
          onValueUpdated((e.target as HTMLSelectElement).value);
        },
      },
      optionVnodes);
}

interface ArrangeByConfig {
  type: 'process'|'thread';
  column: string;
}

function selectDefaultArrangeByConfig(columns: string[]): ArrangeByConfig {
  if (columns.includes('utid')) {
    return {
      type: 'thread',
      column: 'utid',
    };
  }
  if (columns.includes('upid')) {
    return {
      type: 'process',
      column: 'upid',
    };
  }
  for (const column of columns) {
    if (column.endsWith('_utid')) {
      return {
        type: 'thread',
        column,
      };
    }
  }
  for (const column of columns) {
    if (column.endsWith('_upid')) {
      return {
        type: 'process',
        column,
      };
    }
  }
  return {
    type: 'thread',
    column: columns[0],
  };
}

export class AddDebugTrackMenu implements
    m.ClassComponent<AddDebugTrackMenuAttrs> {
  readonly columns: string[];

  name: string = '';
  sliceColumns: SliceColumns;
  arrangeBy?: {
    type: 'thread'|'process',
    column: string,
  };
  groupBy?: string[];

  constructor(vnode: m.Vnode<AddDebugTrackMenuAttrs>) {
    this.columns = [...vnode.attrs.columns];

    const chooseDefaultOption = (name: string) => {
      for (const column of vnode.attrs.columns) {
        if (column === name) return column;
      }
      for (const column of vnode.attrs.columns) {
        if (column.endsWith(`_${name}`)) return column;
      }
      return vnode.attrs.columns[0];
    };

    this.sliceColumns = {
      ts: chooseDefaultOption('ts'),
      dur: chooseDefaultOption('dur'),
      name: chooseDefaultOption('name'),
    };
  }

  private renderArrangeByConfig(): m.Child {
    if (this.groupBy !== undefined) {
      return null;
    }
    if (this.arrangeBy === undefined) {
      return m(TreeNode, {
        left: 'Arrange by',
        right: m(Button, {
          icon: 'add',
          onclick: () => {
            this.arrangeBy = selectDefaultArrangeByConfig(this.columns);
            globals.rafScheduler.scheduleFullRedraw();
          },
        }),
      });
    }
    const arrangeBy = this.arrangeBy;
    return m(TreeNode, {
      left: 'Arrange by',
      right: m(
          'div',
          {
            style: {
              'width': 'max-content',
            },
          },
          renderSelect(
              this.arrangeBy.type,
              [
                'thread',
                'process',
              ],
              (value: string) => {
                arrangeBy.type = value as 'thread' | 'process';
                globals.rafScheduler.scheduleFullRedraw();
              }),
          renderSelect(
              this.arrangeBy.column,
              this.columns,
              (value: string) => {
                arrangeBy.column = value;
                globals.rafScheduler.scheduleFullRedraw();
              }),
          m(Button, {
            icon: 'close',
            onclick: () => {
              this.arrangeBy = undefined;
              globals.rafScheduler.scheduleFullRedraw();
            },
          }),
          ),
    });
  }

  private renderGroupByConfig(): m.Child {
    if (this.arrangeBy !== undefined) return null;
    const selectedColumns: string[] = this.groupBy ?? [];
    const columnsToSelect: string[] =
        this.columns.filter((column) => !selectedColumns.includes(column));
    return m(TreeNode, {
      left: 'Group by',
      right: m(
          'div',
          {
            style: {
              'width': 'max-content',
            },
          },
          ...selectedColumns.map((column) => m(Button, {
                                   label: column,
                                   icon: 'close',
                                   onclick: () => {
                                     this.groupBy = this.groupBy?.filter(
                                         (c) => c !== column);
                                     globals.rafScheduler.scheduleFullRedraw();
                                   },
                                 })),
          m(PopupMenu2, {
            trigger: m(Button, {
              icon: 'add',
            }),
            ...columnsToSelect.map((column) => m(MenuItem, {
                                     label: column,
                                   })),
          }),
          ),
    });
  }

  view(vnode: m.Vnode<AddDebugTrackMenuAttrs>) {
    const renderSelectImpl = (name: 'ts'|'dur'|'name') => {
      return m(TreeNode, {
        left: name,
        right: renderSelect(
            this.sliceColumns[name],
            vnode.attrs.columns,
            (value: string) => {
              this.sliceColumns[name] = value;
            }),
      });
    };
    return [
      m(Tree,
        m(TreeNode, {
          left: 'Name',
          right: m(TextInput, {
            onkeydown: (e: KeyboardEvent) => {
              // Allow Esc to close popup.
              if (e.key === 'Escape') return;
              e.stopPropagation();
            },
            oninput: (e: KeyboardEvent) => {
              if (!e.target) return;
              this.name = (e.target as HTMLInputElement).value;
            },
          }),
        }),
        renderSelectImpl('ts'),
        renderSelectImpl('dur'),
        renderSelectImpl('name'),
        this.renderArrangeByConfig(),
        this.renderGroupByConfig()),
      m(Button, {
        label: 'Show',
        onclick: () => {
          addDebugTrack(
              vnode.attrs.engine,
              vnode.attrs.sqlViewName,
              this.name,
              this.sliceColumns,
              vnode.attrs.columns);
        },
      }),
    ];
  }
}
