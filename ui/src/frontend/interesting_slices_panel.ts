import * as m from 'mithril';

import {Actions} from '../common/actions';
import {fromNs, timeToCode, timeToString} from '../common/time';

import {globals, TableViewSliceDetails} from './globals';
import {Panel} from './panel';
import {
  findUiTrackId,
  horizontalScrollAndZoomToRange,
  verticalScrollToTrack
} from './scroll_helper';

export class InterestingSlicesTable extends Panel {
  view() {
    const rows =
        [m('tr',
           [
             'category',
             'name',
             'timestamp',
             'duration',
             'threadName',
             'processName',
             'args'
           ].map(name => m('td', name)))]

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

    for (const slice of globals.interestingSlices) {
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
            ]));
    }

    return m('.details-panel', [m('div', m('table', rows))]);
  }

  renderCanvas() {}
}
