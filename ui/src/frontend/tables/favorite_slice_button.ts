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

import {assertExists} from '../../base/logging';
import {Engine} from '../../common/engine';
import {globals} from '../globals';

import {refreshFavoriteSlicesData} from './favorite_slices';

function getCurrentEngine(): Engine {
  const config = assertExists(globals.getCurrentEngine());
  return assertExists(globals.engines.get(config.id));
}

export interface SliceFavoriteButtonArgs {
  id: number;
}

export class SliceFavoriteButton implements
    m.ClassComponent<SliceFavoriteButtonArgs> {
  view(vnode: m.Vnode<SliceFavoriteButtonArgs, this>) {
    const favoriteSlices =
        globals.state.nonSerializableState.favoriteSlices.sliceIds;
    const favoriteIndex = favoriteSlices.indexOf(vnode.attrs.id);
    const isFavorite = favoriteIndex >= 0;
    const icon = isFavorite ? 'star' : 'star_outline';

    return m(
        'button.favorite',
        {
          onclick: () => {
            if (!isFavorite) {
              favoriteSlices.push(vnode.attrs.id);
            } else {
              favoriteSlices.splice(favoriteIndex, 1);
            }
            refreshFavoriteSlicesData(getCurrentEngine());
          },
        },
        m('i.material-icons', icon));
  }
}
