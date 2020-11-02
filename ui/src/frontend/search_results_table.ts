import * as m from 'mithril';

import {globals} from './globals';
import {Panel} from './panel';
import {findUiTrackId} from './scroll_helper';

export class SearchResultsTable extends Panel {
  view() {
    const columns = [
      m('th', 'Slice id'),
    ];

    const rows = [m('tr', columns)]

    globals.currentSearchResults.sliceIds.forEach((sliceId, index) => {
      const trackId = globals.currentSearchResults.trackIds[index];
      rows.push(
          m('tr',
            {
              onclick: () => {
                findUiTrackId(+trackId);
              },
              onmousemove: () =>
                  globals.frontendLocalState.setHighlightedSliceId(sliceId),
              onmouseleave: () =>
                  globals.frontendLocalState.setHighlightedSliceId(-1),
            },
            [m('td', sliceId)]));
    });

    return m('.details-panel', [
      m('.details-panel-heading',
        m('h2', `Slices (${globals.currentSearchResults.sliceIds.length})`)),
      m('table', rows),
    ])
  }

  renderCanvas() {}
}
