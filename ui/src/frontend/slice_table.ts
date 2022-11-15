import * as m from 'mithril';

import {Actions} from '../common/actions';
import {ColumnType} from '../common/query_result';
import {TableData} from '../common/state';

import {globals} from './globals';
import {fullscreenModalContainer, ModalDefinition} from './modal';
import {AnyAttrsVnode} from './panel_container';
import {ArgumentPopup} from './pivot_table_redux_argument_popup';
import {PopupMenuButton, PopupMenuItem} from './popup_menu';

export interface SliceTableAttrs {
  data: TableData;
  onAddArgument: (argument: string) => void;
  onRemoveArgument: (argument: string) => void;
}

export class SliceTable implements m.ClassComponent<SliceTableAttrs> {
  showModal = false;
  typedArgument = '';

  view(vnode: m.Vnode<SliceTableAttrs>): m.Child {
    if (this.showModal) {
      fullscreenModalContainer.updateVdom(this.renderModal(vnode.attrs));
    }

    const columns = vnode.attrs.data.columns;
    const idColumnIndex = columns.indexOf('id');
    const trackIdColumnIndex = columns.indexOf('track_id');
    return m(
        'table.slices-table',
        m('thead',
          m('tr',
            columns.map(
                (column, index) =>
                    this.renderHeaderCell(vnode.attrs, column, index >= 4)))),
        m('tbody',
          vnode.attrs.data.rows.map(
              (row) =>
                  this.renderRow(idColumnIndex, trackIdColumnIndex, row))));
  }

  renderHeaderCell(attrs: SliceTableAttrs, column: string, isArgument: boolean):
      m.Child {
    const items: PopupMenuItem[] = [{
      itemType: 'regular',
      text: 'Add argument',
      callback: () => {
        this.showModal = true;
        fullscreenModalContainer.createNew(this.renderModal(attrs));
        globals.rafScheduler.scheduleFullRedraw();
      },
    }];
    if (isArgument) {
      items.push({
        itemType: 'regular',
        text: 'Remove',
        callback: () => {
          attrs.onRemoveArgument(column);
        },
      });
    }
    return m('td', column, m(PopupMenuButton, {
               items,
               icon: 'more_horiz',
             }));
  }

  // TODO(ddrone): code in pivot table is extremely similar, there might be a
  // way to deduplicate it.
  renderModal(attrs: SliceTableAttrs): ModalDefinition {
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
            attrs.onAddArgument(this.typedArgument);
            this.typedArgument = '';
          },
        },
      ],
      onClose: () => {
        this.showModal = false;
      },
    };
  }

  private renderRow(
      idColumnIndex: number, trackIdColumnIndex: number, row: ColumnType[]) {
    return m(
        'tr',
        {
          onclick: () => {
            const sliceId = row[idColumnIndex];
            if (typeof sliceId !== 'number') {
              return;
            }
            const trackId = row[trackIdColumnIndex];
            if (typeof trackId !== 'number') {
              return;
            }
            const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackId];

            globals.dispatch(Actions.selectChromeSlice({
              id: sliceId,
              trackId: uiTrackId,
              table: 'slice',
              scroll: true,
            }));
          },
        },
        row.map((cell) => m('td', cell ?? 'NULL')));
  }
}
