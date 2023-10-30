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

import {v4 as uuidv4} from 'uuid';

import {Actions} from '../../common/actions';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {OnSliceClickArgs} from '../../frontend/base_slice_track';
import {GenericSliceDetailsTab} from '../../frontend/generic_slice_details_tab';
import {globals} from '../../frontend/globals';
import {NamedSliceTrackTypes} from '../../frontend/named_slice_track';
import {NewTrackArgs, TrackBase} from '../../frontend/track';
import {
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
  PrimaryTrackSortKey,
  STR,
} from '../../public';
import {
  CustomSqlDetailsPanelConfig,
  CustomSqlImportConfig,
  CustomSqlTableDefConfig,
  CustomSqlTableSliceTrack,
} from '../custom_sql_table_slices';

import {PageLoadDetailsPanel} from './page_load_details_panel';

export const CRITICAL_USER_INTERACTIONS_KIND =
    'org.chromium.CriticalUserInteraction.track';

enum CriticalUserJourneyType {
  UNKNOWN = 'Unknown',
  PAGE_LOAD = 'PageLoad',
}

function convertToCriticalUserJourneyType(cujType: string):
    CriticalUserJourneyType {
  switch (cujType) {
    case CriticalUserJourneyType.PAGE_LOAD:
      return CriticalUserJourneyType.PAGE_LOAD;
    default:
      return CriticalUserJourneyType.UNKNOWN;
  }
}

export class CriticalUserInteractionTrack extends
    CustomSqlTableSliceTrack<NamedSliceTrackTypes> {
  static readonly kind = CRITICAL_USER_INTERACTIONS_KIND;

  static create(args: NewTrackArgs): TrackBase {
    return new CriticalUserInteractionTrack(args);
  }

  private currentDetailsPanel = {
    kind: GenericSliceDetailsTab.kind,
    config: {
      sqlTableName: this.tableName,
      title: 'Chrome Interaction',
    },
  };

  getSqlDataSource(): CustomSqlTableDefConfig {
    return {
      columns: [
        // The scoped_id is not a unique identifier within the table; inject
        // an arbitrary unique row id to index into the table for slice
        // selection.
        'ROW_NUMBER() OVER(ORDER BY ts) AS id',
        'scoped_id',
        'name',
        'ts',
        'dur',
        'type',
      ],
      sqlTableName: 'chrome_interactions',
    };
  }

  getDetailsPanel(args: OnSliceClickArgs<NamedSliceTrackTypes['slice']>):
      CustomSqlDetailsPanelConfig {
    this.asyncGetDetailsPanel(args.slice.id);
    return this.currentDetailsPanel;
  }

  private async asyncGetDetailsPanel(id: number) {
    const queryResult = await this.engine.query(`
      SELECT
        name
      FROM ${this.tableName}
      WHERE id = ${id}`);

    const iter = queryResult.firstRow({
      name: STR,
    });

    let detailsPanel = this.currentDetailsPanel;
    switch (convertToCriticalUserJourneyType(iter.name)) {
      case CriticalUserJourneyType.PAGE_LOAD:
        detailsPanel = {
          kind: PageLoadDetailsPanel.kind,
          config: {
            sqlTableName: this.tableName,
            title: 'Chrome Page Load',
          },
        };
        break;
      default:
        break;
    }

    this.currentDetailsPanel = detailsPanel;
  }

  getSqlImports(): CustomSqlImportConfig {
    return {
      modules: ['chrome.interactions'],
    };
  }
}

export function addCriticalUserInteractionTrack() {
  const trackKey = uuidv4();
  globals.dispatchMultiple([
    Actions.addTrack({
      key: trackKey,
      uri: CriticalUserInteractionTrack.kind,
      name: `Chrome Interactions`,
      trackSortKey: PrimaryTrackSortKey.DEBUG_TRACK,
      trackGroup: SCROLLING_TRACK_GROUP,
    }),
    Actions.toggleTrackPinned({trackKey}),
  ]);
}

class CriticalUserInteractionPlugin implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    ctx.registerStaticTrack({
      uri: CriticalUserInteractionTrack.kind,
      kind: CriticalUserInteractionTrack.kind,
      displayName: 'Chrome Interactions',
      track: (trackCtx) => new CriticalUserInteractionTrack(
          {engine: ctx.engine, trackKey: trackCtx.trackKey}),
    });
  }

  onActivate(ctx: PluginContext): void {
    ctx.addCommand({
      id: 'perfetto.CriticalUserInteraction.AddInteractionTrack',
      name: 'Add Chrome Interactions track',
      callback: () => addCriticalUserInteractionTrack(),
    });
  }
}

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.CriticalUserInteraction',
  plugin: CriticalUserInteractionPlugin,
};
