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

import {Actions} from '../../common/actions';
import {EngineProxy} from '../../common/engine';
import {Slice, SlicesSqlData} from '../../common/state';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from '../bottom_tab';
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

export class FavSlicesBottomTab extends BottomTab {
  static readonly kind = 'org.perfetto.FavSlicesBottomTab';
  modalHolder: AttributeModalHolder;
  engine: EngineProxy;
  lastRequestedData = 0;
  currentlyRequestingData = -1;
  data: SlicesSqlData = {
    slices: [],
    argumentNames: [],
  };

  static create(args: NewBottomTabArgs): FavSlicesBottomTab {
    return new FavSlicesBottomTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.engine = args.engine;
    this.tableData = new TableData(this.data.slices);
    this.modalHolder = new AttributeModalHolder((arg) => {
      const data = globals.state.nonSerializableState.favoriteSlices;
      data.argNames.push(arg);
      data.stateVersion++;
    });
  }

  getTitle(): string {
    return 'Favorite slices';
  }

  renderTabCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize): void {}

  tableData: TableData<Slice>;

  loading(): m.Children {
    return 'Loading';
  }

  viewTab(): m.Children {
    const state = globals.state.nonSerializableState.favoriteSlices;
    const version = state.stateVersion;
    if (this.currentlyRequestingData < version) {
      this.currentlyRequestingData = version;
      getSlices(
          this.engine,
          [`slice.id in (${state.sliceIds.join(', ')})`],
          state.argNames)
          .then((data) => {
            this.data = data;
            this.tableData = new TableData(this.data.slices);
            this.lastRequestedData = version;
            // globals.rafScheduler.scheduleFullRedraw();
          });

      return this.loading();
    } else if (this.lastRequestedData < version) {
      // Don't have the latest data, but already made a request - need to
      // display 'Loading' message still, but no need to initiate any request.
      return this.loading();
    }


    const columns = this.columnDescriptors();

    this.modalHolder.update();

    return m('.favorite-slices', m(Table, {
               data: this.tableData,
               columns,
             }));
  }

  columnDescriptors(): ColumnDescriptor<Slice>[] {
    const result: ColumnDescriptor<Slice>[] = [
      numberColumn('ID', (slice) => slice.id),
      numberColumn('Track ID', (slice) => slice.trackId),
      stringColumn('Name', (slice) => slice.name),
      stringColumn('Category', (slice) => slice.category),
    ];

    const data = globals.state.nonSerializableState.favoriteSlices;
    for (let i = 0; i < data.argNames.length; i++) {
      result.push({
        name: data.argNames[i],
        render: (row: Slice) => {
          const arg = row.arguments[i];
          if (arg instanceof Uint8Array) {
            return '<array>';
          }
          return `${arg}`;
        },
        contextMenu: [{
          itemType: 'regular',
          text: 'Remove',
          callback: () => {
            data.argNames.splice(i, 1);
            data.stateVersion++;
            globals.rafScheduler.scheduleFullRedraw();
          },
        }],
      });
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

bottomTabRegistry.register(FavSlicesBottomTab);
