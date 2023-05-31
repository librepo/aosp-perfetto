// Copyright (C) 2023 The Android Open Source Project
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

import {NamedSliceTrack, NamedSliceTrackTypes} from '../../frontend/named_slice_track';
import {NewTrackArgs} from '../../frontend/track';
import {PluginContext} from '../../common/plugin_api';
import {Selection} from '../../common/state';
import {TPTime} from '../../common/time';
import {OnSliceClickArgs} from '../../frontend/base_slice_track';
import {globals} from '../../frontend/globals';
import {Actions} from '../../common/actions';
import {CUSTOM_DETAILS_PANEL_TYPE, CustomDetailsTab, CustomDetailsTabConfig} from '../../frontend/custom_details_panel';
import {CURRENT_SELECTION_TAG} from '../../frontend/details_panel';

export const CUSTOM_DATA_PLUGIN_ID = 'perfetto.CustomDataTrack';

export type DetailsPanelConfig =
    (CustomDetailsTabConfig)&{detailsPanelKind: string;};

export interface CustomDataTrackSelection {
  kind: 'CUSTOM_DATA';
  id: number;
  sqlTableName: string;
  start: TPTime;
  duration: TPTime;
  trackType: string;
  detailsPanel? : DetailsPanelConfig
}

export interface CustomDataTrackConfig {
 tableDefSql: string;
 ts: TPTime;
 dur: TPTime;
 id: string;
 trackType: string;
 isSelectionHandledImpl?:
     (newSelection?: Selection, trackId?: string) => boolean;
 onSliceClickImpl? :
     (args: OnSliceClickArgs<CustomDataTrackTypes['slice']>,
      trackId? : string) => void;
 detailsPanel? : DetailsPanelConfig
}

export interface CustomDataTrackTypes extends NamedSliceTrackTypes {
 config: CustomDataTrackConfig;
}

export class CustomDataTrack extends NamedSliceTrack<CustomDataTrackTypes> {
 static readonly kind = 'CustomDataTrack';
 createdModels = false;
 static create(args: NewTrackArgs) {
   return new CustomDataTrack(args);
 }

 constructor(args: NewTrackArgs) {
   super(args);
 }

 async initSqlTable(tableName: string): Promise<void> {
   if (this.createdModels) {
      return;
    }

   await this.engine.query(`
     CREATE VIEW ${tableName} AS ${this.config.tableDefSql}
   `);
   this.createdModels = true;
 }

 isSelectionHandled(selection: Selection) {
   if (this.config.isSelectionHandledImpl !== undefined) {
     return this.config.isSelectionHandledImpl(selection, this.trackId);
   } else {
     return super.isSelectionHandled(selection);
   }
 }

  onSliceClick(args: OnSliceClickArgs<CustomDataTrackTypes['slice']>) {
    if (this.config.onSliceClickImpl !== undefined) {
      this.config.onSliceClickImpl(args, this.trackId);
    } else {
      globals.dispatch(Actions.selectCustomDataSlice({
        id: args.slice.id,
        sqlTableName: this.tableName,
        start: args.slice.start,
        duration: args.slice.duration,
        trackType: this.config.trackType,
        detailsPanel: this.config.detailsPanel,
      }));
    }
  }
}

export function onDetailsPanelSelectionChange(newSelection?: Selection) {
  if (newSelection === undefined ||
      newSelection.kind !== 'CUSTOM_DATA') {
    return;
  }
  const bottomTabList = globals.bottomTabList;
  if (!bottomTabList) return;

  if (newSelection.detailsPanel === undefined) {
    return;
  }

  switch (newSelection.detailsPanel.detailsPanelKind) {
    case CUSTOM_DETAILS_PANEL_TYPE:
      bottomTabList.addTab({
        kind: CustomDetailsTab.kind,
        tag: CURRENT_SELECTION_TAG,
        config: {
          sqlTableName: newSelection.sqlTableName,
          id: newSelection.id,
          title: newSelection.detailsPanel.title,
          columns: newSelection.detailsPanel.columns,
        },
      });
      break;
    default:
      break;
  }
}

function activate(ctx: PluginContext) {
  ctx.registerTrack(CustomDataTrack);
  ctx.registerOnDetailsPanelSelectionChange(onDetailsPanelSelectionChange);
}

export const plugin = {
  pluginId: CUSTOM_DATA_PLUGIN_ID,
  activate,
};
