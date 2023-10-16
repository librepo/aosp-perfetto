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

import {v4 as uuidv4} from 'uuid';

import {AddTrackArgs} from '../../common/actions';
import {Engine} from '../../common/engine';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {NamedSliceTrackTypes} from '../../frontend/named_slice_track';
import {NewTrackArgs, TrackBase} from '../../frontend/track';
import {
  Plugin,
  PluginContext,
  PluginDescriptor,
  PrimaryTrackSortKey,
} from '../../public';
import {
  CustomSqlDetailsPanelConfig,
  CustomSqlTableDefConfig,
  CustomSqlTableSliceTrack,
} from '../custom_sql_table_slices';

import {CriticalUserInteractionDetailsPanel} from './details_panel';
import {featureFlags} from '../../common/feature_flags';

export const ENABLE_CUI_JANK_PLUGIN = featureFlags.register({
  id: 'enableCriticalUserInteractionPlugin',
  name: 'Enable Critical User Interaction (CUI) Plugin',
  description: 'Adds new tracks/visualizations for critical user interactions.',
  defaultValue: false,
});

export class CriticalUserInteractionTrack extends
    CustomSqlTableSliceTrack<NamedSliceTrackTypes> {
  static readonly kind = 'org.chromium.CriticalUserInteraction.all';

  static create(args: NewTrackArgs): TrackBase {
    return new CriticalUserInteractionTrack(args);
  }

  static async getTrackSpec(engine: Engine): Promise<AddTrackArgs> {
    await engine.query(
        'INCLUDE PERFETTO MODULE chrome.critical_user_interactions;');

    return {
      id: uuidv4(),
      engineId: engine.id,
      kind: CriticalUserInteractionTrack.kind,
      trackSortKey: PrimaryTrackSortKey.ASYNC_SLICE_TRACK,
      name: 'Chrome Critical User Interactions',
      config: {},
      trackGroup: SCROLLING_TRACK_GROUP,
    };
  }

  getSqlDataSource(): CustomSqlTableDefConfig {
    return {
      columns: ['id', 'name', 'ts', 'dur', 'type'],
      sqlTableName: 'chrome_critical_user_interactions',
    };
  }

  getDetailsPanel(): CustomSqlDetailsPanelConfig {
    return {
      kind: CriticalUserInteractionDetailsPanel.kind,
      config: {
        sqlTableName: this.tableName,
        title: 'Chrome Critical User Interaction',
      },
    };
  }
}

class CriticalUserInteractionPlugin implements Plugin {
  onActivate(ctx: PluginContext): void {
    ctx.LEGACY_registerTrack(CriticalUserInteractionTrack);
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.CriticalUserInteraction',
  plugin: CriticalUserInteractionPlugin,
};
