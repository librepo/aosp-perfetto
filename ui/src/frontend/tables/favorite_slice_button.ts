// Copyright (C) 2022 The Android Open Source Project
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

import {globals} from '../globals';
import {Icon} from '../widgets/icon';

import {addSlicesTabArgs} from './slices_tab';

const FAVORITE_SLICES_TAG = 'fav_slices';

export interface SliceFavoriteButtonArgs {
  id: number;
}

export class SliceFavoriteButton implements
    m.ClassComponent<SliceFavoriteButtonArgs> {
  view(vnode: m.Vnode<SliceFavoriteButtonArgs, this>) {
    const favoriteSlices = globals.state.nonSerializableState.favoriteSlices;
    const favoriteIndex = favoriteSlices.sliceIds.indexOf(vnode.attrs.id);
    const isFavorite = favoriteIndex >= 0;

    // TODO(ddrone): this should preferably be a Button component, but for that
    // `.details-panel button` rule should be removed in order to avoid
    // interference.
    return m(
        'button.favorite',
        {
          onclick: () => {
            const tabList = globals.bottomTabList;
            if (tabList !== undefined) {
              tabList.closeTabByTag(FAVORITE_SLICES_TAG);
            }

            if (!isFavorite) {
              favoriteSlices.sliceIds.push(vnode.attrs.id);
            } else {
              favoriteSlices.sliceIds.splice(favoriteIndex, 1);
            }

            if (favoriteSlices.sliceIds.length > 0 && tabList !== undefined) {
              tabList.addTab(addSlicesTabArgs(FAVORITE_SLICES_TAG, {
                tabName: 'Favorite slices',
                sliceIds: favoriteSlices.sliceIds,
                argNames: favoriteSlices.argNames,
                argNamesUpdate: (newArgs) => {
                  favoriteSlices.argNames = newArgs;
                },
              }));
            }

            globals.rafScheduler.scheduleFullRedraw();
          },
        },
        m(Icon, {
          icon: 'star',
          filled: isFavorite,
        }));
  }
}
