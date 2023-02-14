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
import {ColumnType} from '../../common/query_result';
import {SortDirection, SqlTableData} from '../../common/state';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from '../bottom_tab';
import {globals} from '../globals';
import {fullscreenModalContainer, ModalDefinition} from '../modal';
import {PanelSize} from '../panel';
import {AnyAttrsVnode} from '../panel_container';
import {ArgumentPopup} from '../pivot_table_redux_argument_popup';
import {popupMenuIcon} from '../popup_menu';

import {refreshFavoriteSlicesData} from './favorite_slice_button';
import {TableComponent} from './table_component';
import {ColumnDescriptor, TableData} from './types';

type ComparisonFn<X> = (a: X, b: X) => number;

function comparingBy<T, S>(
    getter: (t: T) => S,
    comparison: ComparisonFn<S>,
    sortDirection?: SortDirection): ComparisonFn<T> {
  // If direction is descending, multiply the comparison by -1 to flip the
  // order. Otherwise, keep it as it is (by multiplying by one).
  const multiplier = sortDirection === 'DESC' ? -1 : 1;
  return (x, y) => {
    return multiplier * comparison(getter(x), getter(y));
  };
}

function compareSqlData(a: ColumnType, b: ColumnType): number {
  if (typeof a === 'number' && typeof b === 'number') {
    return a - b;
  }
  if (typeof a === 'string' && typeof b === 'string') {
    // TODO(ddrone): is localeCompare the right function here?
    return a.localeCompare(b);
  }
  if (a === null) {
    return (b === null) ? 0 : -1;
  }
  if (b === null) {
    return 1;
  }
  // TODO(ddrone): figure out how to handle this
  throw new Error('undandled comparison case');
}

export class AttributeModalHolder {
  showModal = false;
  typedArgument = '';

  callback: (arg: string) => void;

  constructor(callback: (arg: string) => void) {
    this.callback = callback;
  }

  show() {
    this.showModal = true;
    fullscreenModalContainer.createNew(this.renderModal());
    globals.rafScheduler.scheduleFullRedraw();
  }

  renderModal(): ModalDefinition {
    return {
      title: 'Enter argument name',
      content: m(ArgumentPopup, {
                 knownArguments: globals.state.nonSerializableState
                                     .pivotTableRedux.argumentNames,
                 onArgumentChange: (arg) => {
                   this.typedArgument = arg;
                 },
               }) as AnyAttrsVnode,
      buttons: [
        {
          text: 'Add',
          action: () => {
            this.callback(this.typedArgument);
            this.typedArgument = '';
          },
        },
      ],
      onClose: () => {
        this.showModal = false;
      },
    };
  }

  render() {
    if (this.showModal) {
      fullscreenModalContainer.updateVdom(this.renderModal());
    }
  }
}


function sqlDescriptors(
    modalHolder: AttributeModalHolder,
    table: SqlTableData,
    tableData: TableData<ColumnType[]>): ColumnDescriptor<ColumnType[]>[] {
  const result: ColumnDescriptor<ColumnType[]>[] = [];

  for (let i = 0; i < table.columns.length; i++) {
    const column = table.columns[i];
    // TODO(ddrone): absolutely cursed; simplify
    const sortDirection = tableData.sortingInfo === undefined ?
        undefined :
        (tableData.sortingInfo.index === i ? tableData.sortingInfo.direction :
                                             undefined);
    const newSortDirection = sortDirection === 'ASC' ? 'DESC' : 'ASC';
    result.push({
      name: column,
      render: (row) => {
        const value = row[i];
        if (value !== null && typeof value === 'object') {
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
            tableData.reorder(
                comparingBy((row) => row[i], compareSqlData, newSortDirection));
            tableData.sortingInfo = {
              index: i,
              // TODO(ddrone): add support for flipping the direction of sort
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
      // TODO: abstract this somehow?
      const id = row[0];
      const trackId = row[1];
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
          modalHolder.show();
        },
      }],
    },
  });

  return result;
}

export class FavSlicesBottomTab extends BottomTab {
  static readonly kind = 'org.perfetto.FavSlicesBottomTab';
  modalHolder: AttributeModalHolder;

  static create(args: NewBottomTabArgs): FavSlicesBottomTab {
    return new FavSlicesBottomTab(args);
  }

  get data() {
    return globals.state.nonSerializableState.favoriteSlices.tableData;
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    // TODO(ddrone): this code is quite generic; extract to a separate
    // component?
    this.tableData = new TableData(this.data.rows);

    this.modalHolder = new AttributeModalHolder((arg) => {
      const data = globals.state.nonSerializableState.favoriteSlices;
      data.argNames.push(arg);
      refreshFavoriteSlicesData();
    });
  }

  getTitle(): string {
    return 'Favorite slices';
  }

  renderTabCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize): void {}

  tableData: TableData<ColumnType[]>;

  viewTab(): m.Children {
    const columns = sqlDescriptors(this.modalHolder, this.data, this.tableData);

    this.modalHolder.render();

    return m(
        '.favorite-slices',
        m(TableComponent,
          {data: this.tableData, columns, attrsModalHolder: this.modalHolder}));
  }
}

bottomTabRegistry.register(FavSlicesBottomTab);
