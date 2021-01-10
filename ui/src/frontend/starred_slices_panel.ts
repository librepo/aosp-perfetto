import * as m from 'mithril';

import {Actions} from '../common/actions';
import {fromNs, timeToCode, timeToString} from '../common/time';

import {globals, TableViewSliceDetails} from './globals';
import {STAR} from './icons';
import {Panel} from './panel';
import {
  findUiTrackId,
  horizontalScrollAndZoomToRange,
  verticalScrollToTrack
} from './scroll_helper';

export class StarredSlicesTable extends Panel {
  view() {
    const header = m('tr', [
      'category',
      'name',
      'timestamp',
      'duration',
      'threadName',
      'processName',
      'args',
      '',  // unstar button.
    ].map(name => m('td', name)));

    const rows = [];

    const onClickHandler =
        (slice: TableViewSliceDetails, remainOnSameTab: boolean) => {
          const start = fromNs(slice.timestamp);
          const end = start + fromNs(Math.max(slice.duration, 1));
          const uiTrackId = findUiTrackId(slice.trackId);
          if (uiTrackId === null) return;
          verticalScrollToTrack(uiTrackId, true);
          horizontalScrollAndZoomToRange(start, end);
          globals.makeSelection(
              Actions.selectChromeSlice(
                  {id: slice.sliceId, trackId: uiTrackId, table: 'slice'}),
              remainOnSameTab ? globals.frontendLocalState.currentTab :
                                'current_selection'

          );
        };

    for (const slice of globals.starredSlices) {
      const relativeStart =
          fromNs(slice.timestamp) - globals.state.traceTime.startSec;
      rows.push(
          m('tr',
            {
              onclick: () => onClickHandler(slice, true),
              ondblclick: () => onClickHandler(slice, false)
            },
            [
              m('td', slice.category),
              m('td', slice.name),
              m('td', timeToCode(relativeStart)),
              m('td', timeToString(fromNs(slice.duration))),
              m('td', slice.threadName),
              m('td', slice.processName),
              m('td', slice.args),
              m('td',
                m('i.material-icons.track-button',
                  {
                    onclick: () => {
                      globals.dispatch(Actions.setSliceIsStarred({
                        sliceId: slice.sliceId,
                        isStarred: false,
                      }));
                    },
                  },
                  STAR)),
            ]));
    }

    return m(
        'div',
        m(
            'header.overview',
            m('button.query-ctrl',
              {
                onclick: () => {
                  globals.dispatch(Actions.clearStarredSlices({}));
                }
              },
              'Clear'),
            ),
        m('.query-table-contailer',
          m('table.query-table', m('thead', header), m('tbody', rows))));
  }

  renderCanvas() {}
}
