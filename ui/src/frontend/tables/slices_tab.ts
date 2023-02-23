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

import {compareSqlData, comparingBy} from '../../base/comparison_utils';
import {Actions} from '../../common/actions';
import {EngineProxy} from '../../common/engine';
import {Slice, SlicesSqlData} from '../../common/state';
import {
  AddTabArgs,
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../bottom_tab';
import {globals} from '../globals';
import {PanelSize} from '../panel';

import {AttributeModalHolder} from './attribute_modal_holder';
import {getSlices} from './slice_table_utils';
import {
  ColumnDescriptor,
  numberColumn,
  stringColumn,
  Table,
  TableData,
} from './table';

type TabLoadingState = 'no_data'|'requested'|'ready';

interface SlicesTabConfig {
  tabName: string;
  sliceIds: number[];
  argNames: string[];
  argNamesUpdate: (newArgs: string[]) => void;
}

// Typed wrapper to compensate for AddTabArgs config being untyped.
export function addSlicesTabArgs(
    tag: string, config: SlicesTabConfig): AddTabArgs {
  return {kind: SlicesBottomTab.kind, tag, config};
}

export class SlicesBottomTab extends BottomTab<SlicesTabConfig> {
  static readonly kind = 'org.perfetto.SlicesBottomTab';
  modalHolder: AttributeModalHolder;
  engine: EngineProxy;
  loadingState: TabLoadingState = 'no_data';
  data: SlicesSqlData = {
    slices: [],
    argumentNames: [],
  };
  argNames: Set<string> = new Set();

  static create(args: NewBottomTabArgs): SlicesBottomTab {
    return new SlicesBottomTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.engine = args.engine;
    this.tableData = new TableData(this.data.slices);
    this.modalHolder = new AttributeModalHolder((arg) => {
      this.addArg(arg);
    });
    this.argNames = new Set(this.config.argNames);
  }

  private addArg(arg: string) {
    this.argNames.add(arg);
    this.loadingState = 'no_data';
    this.config.argNamesUpdate([...this.argNames]);
  }

  private removeArg(arg: string) {
    this.argNames.delete(arg);
    this.loadingState = 'no_data';
    this.config.argNamesUpdate([...this.argNames]);
  }

  getTitle(): string {
    return this.config.tabName;
  }

  renderTabCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize): void {}

  tableData: TableData<Slice>;

  loading(): m.Children {
    return 'Loading';
  }

  viewTab(): m.Children {
    switch (this.loadingState) {
      case 'no_data':
        this.loadingState = 'requested';
        getSlices(
            this.engine,
            [`slice.id in (${this.config.sliceIds.join(', ')})`],
            [...this.argNames])
            .then((data) => {
              this.data = data;
              this.tableData.setItems(data.slices);
              this.loadingState = 'ready';
            });
        return this.loading();
      case 'requested':
        return this.loading();
      case 'ready':
        const columns = this.columnDescriptors();

        this.modalHolder.update();

        return m('.favorite-slices', m(Table, {
                   data: this.tableData,
                   columns,
                 }));
    }
  }

  columnDescriptors(): ColumnDescriptor<Slice>[] {
    const result: ColumnDescriptor<Slice>[] = [
      numberColumn('ID', (slice) => slice.id),
      numberColumn('Track ID', (slice) => slice.trackId),
      stringColumn('Name', (slice) => slice.name),
      stringColumn('Category', (slice) => slice.category),
    ];

    let i = 0;
    for (const arg of this.argNames) {
      const index = i;
      result.push({
        name: arg,
        render: (row: Slice) => {
          const arg = row.arguments[index];
          if (arg instanceof Uint8Array) {
            return '<array>';
          }
          return `${arg}`;
        },
        ordering: comparingBy((row) => row.arguments[index], compareSqlData),
        contextMenu: [{
          itemType: 'regular',
          text: 'Remove',
          callback: () => {
            this.removeArg(arg);
          },
        }],
      });
      i++;
    }

    result.push({
      // Empty column name to avoid anything in the header.
      name: '',
      render: (row: Slice) => {
        return m(
            'button',
            {
              onclick: () => {
                globals.dispatch(Actions.selectChromeSlice({
                  id: row.id,
                  trackId: globals.state.uiTrackIdByTraceTrackId[row.trackId],
                  table: 'slice',
                  scroll: true,
                }));
              },
            },
            m('i.material-icons', 'arrow_right'));
      },
      contextMenu: [
        {
          itemType: 'regular',
          text: 'Add argument',
          callback: () => {
            this.modalHolder.start();
          },
        },
        {
          itemType: 'regular',
          text: 'Restore original order',
          callback: () => {
            this.tableData.resetOrder();
            globals.rafScheduler.scheduleFullRedraw();
          },
        },
      ],
    });

    return result;
  }
}

bottomTabRegistry.register(SlicesBottomTab);
