// Copyright (C) 2019 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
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

import { assertExists } from '../base/logging';
import {Lazy} from '../base/lazy';
import {NUM, STR} from '../common/query_result';

import {
  argsDict,
  ArgsDict,
  ArgValue,
  getArgsFromSql,
  renderDetails,
  stringValue
} from './details';
import {getSliceDetails, renderSliceDetails, SliceDetails} from './details_helpers';
import {
  DetailsPanel,
  detailsPanelRegistry,
  NewDetailsPanelArgs,
} from './details_panel_v2';
import { Engine } from '../common/engine';

type Config = {
  tableName: string,
  sliceId: number,
};

export const CHROME_SLICE_PANEL_KIND = 'perfetto.ChromeSliceDetailsPanel';

type View = {
  id?: number;
  parentId?: number;
  isShown?: boolean;
  isDirty?: boolean;
  className?: string;
  resourceName?: string;

  parentView?: View;
  childViews: View[];
};

type Activity = {
  name?: string;
  views: {[id: number]: View};
}

async function getAndroidDumpView(engine: Engine, argSetId: number): Promise<ArgsDict> {
  const result = await engine.query(`
select 
  flat_key as flatKey,
  key,
  display_value as value
from args
where arg_set_id=${argSetId}
  `);

  const activities: {[id: number]: Activity} = {};
  const it = result.iter({
    key: STR,
    value: STR,
  });
  function ensureActivityExists(idx: number): Activity {
    if (!(idx in activities)) {
      activities[idx] = {views: {}};
    }
    return activities[idx];
  }
  function ensureViewExists(activity: Activity, idx: number): View {
    if (!(idx in activity.views)) {
      activity.views[idx] = {
        childViews: [],
      };
    }
    return activity.views[idx];
  }

  for (;it.valid(); it.next()) {
    const matchActivityName = it.key.match(/android_view_dump.activity\[(\d*)\].name/);
    const matchViewAttr = it.key.match(/android_view_dump.activity\[(\d*)\].view\[(\d*)\].(\w*)/);
    if (matchActivityName !== null) {
      const activityIdx = parseInt(matchActivityName[1]);
      ensureActivityExists(activityIdx).name = it.value;
    } else if (matchViewAttr !== null) {
      const activityIdx = parseInt(matchViewAttr[1]);
      const viewIdx = parseInt(matchViewAttr[2]);
      const attr = matchViewAttr[3];
      const view = ensureViewExists(ensureActivityExists(activityIdx), viewIdx);
      if (attr === 'id') {
        view.id = parseInt(it.value);
      } else if (attr === 'parent_id') {
        view.parentId = parseInt(it.value);
      } else if (attr === 'is_shown') {
        view.isShown = it.value === 'true';
      } else if (attr === 'is_dirty') {
        view.isDirty = it.value === 'true';
      } else if (attr === 'class_name') {
        view.className = it.value;
      } else if (attr === 'resource_name') {
        view.resourceName = it.value;
      } else {
        throw new Error(`Unknown view attribute: ${attr}`);
      }
    }
  }

  const args: {[name: string]: ArgValue} = {};

  for (const activity of Object.values(activities)) {
    const viewsById: {[id: number]: View} = {};
    for (const view of Object.values(activity.views)) {
      if (view.id)
        viewsById[view.id] = view;
    }
    for (const view of Object.values(activity.views)) {
      if (view.parentId && view.parentId !== -1 && view.parentId in viewsById) {
        const parentView = viewsById[view.parentId];
        parentView.childViews.push(view);
        view.parentView = parentView;
      }
    }

    function getViewDescription(view: View): string {
      const tags = [];
      if (view.isDirty)
        tags.push('dirty');
      if (view.isShown)
        tags.push('shown');
      const tagString = tags.length === 0 ? '' : `[${tags.join(',')}]`;
      return `${view.className} (${view.resourceName}) ${tagString}`;
    }

    function renderView(view: View): ArgValue {
      if (view.childViews.length === 0) {
        return stringValue('');
      }
      const children: {[name: string]: ArgValue} = {};
      for (const child of view.childViews) {
        children[getViewDescription(child)] = renderView(child);
      }
      return argsDict(children);
    }

    const views: {[name: string]: ArgValue} = {};
    for (const view of Object.values(activity.views)) {
      if (view.parentView === undefined) {
        views[getViewDescription(view)] = renderView(view);
      }
    }

    args[`Activity ${activity.name}`] = argsDict(views);
  }

  return argsDict(args);
}

class ChromeSlicePanel extends DetailsPanel<Config> {
  static readonly kind = CHROME_SLICE_PANEL_KIND;

  sliceDetails: Lazy<SliceDetails>;
  argsDetails: Lazy<ArgsDict>;
  androidViewDumpArgs?: Lazy<ArgsDict>;

  static create(args: NewDetailsPanelArgs): ChromeSlicePanel {
    return new ChromeSlicePanel(args);
  }

  private async getArgSetId(sliceId: number): Promise<number | undefined> {
    const result = await this.engine.query(`
select
  arg_set_id as argSetId
from slice
where id=${sliceId}
`);
    const it = result.iter({
      argSetId: NUM,
    });

    if (!it.valid()) {
      return undefined;
    }

    return it.argSetId;
  }

  private async getArgs(sliceId: number): Promise<ArgsDict> {
    return getArgsFromSql(this.engine, assertExists(await this.getArgSetId(sliceId)));
  }

  constructor(args: NewDetailsPanelArgs) {
    super(args);

    this.sliceDetails = Lazy.fromPromise(getSliceDetails(
        this.engine, this.config.sliceId, this.config.tableName));
    this.argsDetails = Lazy.fromPromise(this.getArgs(this.config.sliceId));
  }

  getTitle(): string {
    return 'Current Selection';
  }

  getFilteredArgs(): Lazy<ArgsDict> {
    if (this.sliceDetails.value?.category !== 'disabled-by-default-android_view_hierarchy') {
      return this.argsDetails;
    }
    if (!this.androidViewDumpArgs) {
      this.androidViewDumpArgs = Lazy.fromPromise((async () => {
        const argSetId = await this.getArgSetId(this.config.sliceId);
        return await getAndroidDumpView(this.engine, assertExists(argSetId));
      })());
    }
    return this.androidViewDumpArgs;
  }

  view(): void|m.Children {
    return m(
        '.details-panel',
        m('.details-panel-heading', m('h2', `Slice Details`)),
        m('.details-table-multicolumn', [
          renderDetails(
              {
                args: this.sliceDetails.then(renderSliceDetails),
              },
              '.half-width-panel'),
          renderDetails(
              {
                title: 'Arguments',
                args: this.getFilteredArgs(),
              },
              '.half-width-panel'),
        ]));
  }

  renderCanvas() {}
}

detailsPanelRegistry.register(ChromeSlicePanel);
