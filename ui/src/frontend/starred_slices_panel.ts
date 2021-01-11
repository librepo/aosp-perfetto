import * as m from 'mithril';

import {Actions} from '../common/actions';

import {globals} from './globals';
import {Panel} from './panel';
import {buildSliceDetailsTable} from './slice_details_table';

export class StarredSlicesTable extends Panel {
  view() {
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
        buildSliceDetailsTable(globals.starredSlices));
  }

  renderCanvas() {}
}
