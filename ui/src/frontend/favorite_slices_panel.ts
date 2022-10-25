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

import {Actions} from '../common/actions';
import {featureFlags} from '../common/feature_flags';

import {globals} from './globals';
import {Panel} from './panel';

export const favoriteSlicesFlag = featureFlags.register({
  id: 'favoriteSlices',
  name: 'Favorite slices',
  description: 'Add an ability to preserve slices in a list of favorites',
  defaultValue: false,
});

export class FavoriteSlicesPanel extends Panel {
  view() {
    const list = [];
    for (const [id, slice] of globals.state.nonSerializableState.favoriteSlices
             .entries()) {
      const label =
          slice.slice.name === undefined ? `Slice ${id}` : slice.slice.name;
      list.push(m(
          'li',
          m('button',
            {
              onclick: () => {
                if (slice.slice.id !== undefined && slice.selection !== null &&
                    slice.selection.trackId !== undefined) {
                  globals.makeSelection(Actions.selectChromeSlice({
                    id: slice.slice.id,
                    trackId: slice.selection.trackId,
                    table: 'slice',
                    scroll: true,
                  }));
                }
              },
            },
            label)));
    }

    return m('ul', list);
  }

  renderCanvas() {}
}
