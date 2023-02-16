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

import {
  compareSqlData,
  comparingBy,
  SortDirection,
} from '../../base/comparison_utils';
import {Actions} from '../../common/actions';
import {EngineLike, EngineProxy} from '../../common/engine';
import {ColumnType} from '../../common/query_result';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from '../bottom_tab';
import {globals} from '../globals';
import {PanelSize} from '../panel';
import {popupMenuIcon} from '../popup_menu';

import {AttributeModalHolder} from './attribute_modal_holder';
import {getSlices} from './slice_table_utils';
import {TableComponent} from './table_component';
import {ColumnDescriptor, SortingInfo, TableData} from './types';

function sortIndex(index: number, sortingInfo?: SortingInfo): SortDirection|
    undefined {
  if (sortingInfo === undefined) {
    return undefined;
  }
  return sortingInfo.index === index ? sortingInfo.direction : undefined;
}

const FAVORITE_SLICES_TAG = 'fav_slices';

export async function refreshFavoriteSlicesData(engine: EngineLike) {
  const state = globals.state.nonSerializableState.favoriteSlices;
  const sliceIds = state.sliceIds;
  state.tableData = await getSlices(
      engine, [`slice.id in (${sliceIds.join(', ')})`], state.argNames);

  const tabList = globals.bottomTabList;
  if (tabList !== undefined) {
    if (sliceIds.length > 0) {
      tabList.addTab({
        kind: FavSlicesBottomTab.kind,
        tag: FAVORITE_SLICES_TAG,
        config: {},
      });
    } else {
      tabList.closeTabByTag(FAVORITE_SLICES_TAG);
    }
  }

  globals.rafScheduler.scheduleFullRedraw();
}

export class FavSlicesBottomTab extends BottomTab {
  static readonly kind = 'org.perfetto.FavSlicesBottomTab';
  modalHolder: AttributeModalHolder;
  engine: EngineProxy;

  static create(args: NewBottomTabArgs): FavSlicesBottomTab {
    return new FavSlicesBottomTab(args);
  }

  get data() {
    return globals.state.nonSerializableState.favoriteSlices.tableData;
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.engine = args.engine;
    this.tableData = new TableData(this.data.rows);
    this.modalHolder = new AttributeModalHolder((arg) => {
      const data = globals.state.nonSerializableState.favoriteSlices;
      data.argNames.push(arg);
      refreshFavoriteSlicesData(this.engine);
    });
  }

  getTitle(): string {
    return 'Favorite slices';
  }

  renderTabCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize): void {}

  tableData: TableData<ColumnType[]>;

  viewTab(): m.Children {
    const columns = this.columnDescriptors();

    this.modalHolder.update();

    return m(
        '.favorite-slices',
        m(TableComponent,
          {data: this.tableData, columns, attrsModalHolder: this.modalHolder}));
  }

  columnDescriptors(): ColumnDescriptor<ColumnType[]>[] {
    const result: ColumnDescriptor<ColumnType[]>[] = [];

    for (let i = 0; i < this.data.columns.length; i++) {
      const column = this.data.columns[i];
      const sortDirection = sortIndex(i, this.tableData.sortingInfo);
      const newSortDirection = sortDirection === 'ASC' ? 'DESC' : 'ASC';
      result.push({
        name: column,
        render: (row) => {
          const value = row[i];
          if (value !== null && value instanceof Uint8Array) {
            return '<array>';
          }
          return value;
        },
        contextMenu: {
          icon: popupMenuIcon(sortDirection),
          items: [{
            itemType: 'regular',
            text: 'Sort',
            callback: () => {
              this.tableData.reorder(comparingBy(
                  (row) => row[i], compareSqlData, newSortDirection));
              this.tableData.sortingInfo = {
                index: i,
                direction: newSortDirection,
              };
              globals.rafScheduler.scheduleFullRedraw();
            },
          }],
        },
      });
    }

    result.push({
      // Empty column name to avoid anything in the header.
      name: '',
      render: (row) => {
        const id = row[this.data.sliceIdIndex];
        const trackId = row[this.data.trackIdIndex];
        if (typeof id !== 'number' || typeof trackId !== 'number') {
          return null;
        }

        return m(
            'button',
            {
              onclick: () => {
                globals.dispatch(Actions.selectChromeSlice({
                  id,
                  trackId: globals.state.uiTrackIdByTraceTrackId[trackId],
                  table: 'slice',
                  scroll: true,
                }));
              },
            },
            m('i.material-icons', 'arrow_right'));
      },
      contextMenu: {
        icon: 'menu',
        items: [{
          itemType: 'regular',
          text: 'Add argument',
          callback: () => {
            this.modalHolder.start();
          },
        }],
      },
    });

    return result;
  }
}

bottomTabRegistry.register(FavSlicesBottomTab);
