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

import {featureFlags} from '../common/feature_flags';

import {globals} from './globals';
import {Panel} from './panel';
import {getSlices} from './pivot_table_details';
import {SliceTable} from './slice_table';

export const favoriteSlicesFlag = featureFlags.register({
  id: 'favoriteSlices',
  name: 'Favorite slices',
  description: 'Add an ability to preserve slices in a list of favorites',
  defaultValue: false,
});

export async function refreshFavoriteSlicesData() {
  const state = globals.state.nonSerializableState.favoriteSlicesState;
  const sliceIds = state.sliceIds;
  state.tableData =
      await getSlices([`slice.id in (${sliceIds.join(', ')})`], state.argNames);
  globals.rafScheduler.scheduleFullRedraw();
}

export class FavoriteSlicesPanel extends Panel {
  view() {
    const state = globals.state.nonSerializableState.favoriteSlicesState;
    return m(SliceTable, {
      data: state.tableData,
      onAddArgument: (argument: string) => {
        state.argNames.push(argument);
        refreshFavoriteSlicesData();
      },
      onRemoveArgument: (argument: string) => {
        const argIndex = state.argNames.indexOf(argument);
        if (argIndex >= 0) {
          state.argNames.splice(argIndex, 1);
          refreshFavoriteSlicesData();
        }
      },
    });
  }

  renderCanvas() {}
}
