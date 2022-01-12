// Copyright (C) 2021 The Android Open Source Project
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

import {globals} from './globals';
import {Panel} from './panel';
import {findCurrentSelection} from "./keyboard_event_handler";
import {Actions} from '../common/actions';

export class FavoriteSlicesPanel extends Panel {
  view() {
    if (globals.state.favoriteSlices.size === 0) {
      return m('p', `Click a star icon in slice details to add it to a list of
      favorites to be available here. Use this panel to easily go back to
      interesting slices in the current trace.`);
    }

    const list = [];
    for (const [id, slice] of globals.state.favoriteSlices) {
      list.push(
          m('li',
            m('button',
              {
                onclick: () => {
                  console.log(slice);
                  findCurrentSelection(slice.selection, slice.slice);
                  if (slice.slice.id !== undefined) {
                    globals.dispatch(Actions.setHighlightedSliceId({
                      sliceId: slice.slice.id
                    }));
                  }
                  globals.rafScheduler.scheduleFullRedraw();
                }
              },
              `Slice ${id}`)));
    }

    return m('ul', list);
  }

  renderCanvas() {}
}
