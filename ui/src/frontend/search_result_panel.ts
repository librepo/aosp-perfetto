import * as m from 'mithril';

import {Actions} from '../common/actions';
import {DEFAULT_SEARCH_RESULT_SLICES_LIMIT} from '../common/state';

import {globals} from './globals';
import {Panel} from './panel';
import {buildSliceDetailsTable} from './slice_details_table';

export class SearchResultTable extends Panel {
  view() {
    const elements =
        [buildSliceDetailsTable(globals.currentSearchResults.detailedSlices)];

    if (globals.currentSearchResults.detailedSlices.length !==
        globals.currentSearchResults.sliceIds.length) {
      const aBitMoreSlices = Math.min(
          DEFAULT_SEARCH_RESULT_SLICES_LIMIT,
          globals.currentSearchResults.sliceIds.length -
              globals.currentSearchResults.detailedSlices.length);
      elements.push(m('p', [
        `Showing ${
            globals.currentSearchResults.detailedSlices.length} slices out of ${
            globals.currentSearchResults.sliceIds.length}`,
        m('p',
          {
            onclick: () => {
              globals.dispatch(Actions.setDetailedSearchResultsLimit(
                  globals.currentSearchResults.detailedSlices.length +
                  aBitMoreSlices));
            }
          },
          `Show ${aBitMoreSlices} more slices`),
        m('p',
          {
            onclick: () => {
              globals.dispatch(Actions.setDetailedSearchResultsLimit(-1));
            }
          },
          'Show all (might be slow)')
      ]));
    }

    return m('div', elements);
  }

  renderCanvas() {}
}
