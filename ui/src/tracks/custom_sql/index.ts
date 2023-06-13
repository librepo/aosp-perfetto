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

import {Actions} from '../../common/actions';
import {PluginContext} from '../../common/plugin_api';
import {Selection} from '../../common/state';
import {OnSliceClickArgs} from '../../frontend/base_slice_track';
import {SqlObjectDetailsTabConfig} from '../../frontend/details_panel';
import {globals} from '../../frontend/globals';
import {
  NamedSliceTrack,
  NamedSliceTrackTypes,
} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {generateSqlWithInternalLayout} from '../../common/internal_layout_utils';

export interface CustomSqlTrackTypes extends NamedSliceTrackTypes {
  config: {
    tableDefConfig: {
      // Table name
      sqlTableName: string;
      // Table columns
      columns?: string[];
      whereClause?: string;
      orderByClause?: string;
    };
    detailsPanelConfig?: {
      // Type of details panel to create
      kind: string,
      // Config for the details panel
      config: SqlObjectDetailsTabConfig
    };
  }
}

export class CustomSqlTrack extends NamedSliceTrack<CustomSqlTrackTypes> {
  static kind = 'CustomSqlTrack';

  static create(args: NewTrackArgs): Track {
    return new CustomSqlTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    let columns = ['*'];
    if (this.config.tableDefConfig.columns !== undefined) {
      columns = this.config.tableDefConfig.columns;
    }

    const sql = `CREATE VIEW ${tableName} AS ` + generateSqlWithInternalLayout({
      columns: columns,
      sourceTable: this.config.tableDefConfig.sqlTableName,
      whereClause: this.config.tableDefConfig.whereClause,
      orderByClause: this.config.tableDefConfig.orderByClause,
    });

    // const sql = `CREATE VIEW ${tableName} AS SELECT ${columns} FROM ${
    //     this.config.tableDefConfig.sqlTableName}`;
    await this.engine.query(sql);
  }

  isSelectionHandled(selection: Selection) {
    if (selection.kind !== 'GENERIC_SLICE') {
      return false;
    }
    return selection.trackId === this.trackId;
  }

  onSliceClick(args: OnSliceClickArgs<NamedSliceTrackTypes['slice']>) {
    if (this.config.detailsPanelConfig === undefined) {
      return;
    }

    this.config.detailsPanelConfig.config.id = args.slice.id;
    this.config.detailsPanelConfig.config.sqlTableName = this.tableName;

    globals.dispatch(Actions.selectGenericSlice({
      id: args.slice.id,
      sqlTableName: this.tableName,
      start: args.slice.start,
      duration: args.slice.duration,
      trackId: this.trackId,
      detailsPanelConfig: this.config.detailsPanelConfig,
    }));
  }
}

function activate(ctx: PluginContext) {
  ctx.registerTrack(CustomSqlTrack);
}

export const plugin = {
  pluginId: 'perfetto.CustomSqlTrack',
  activate,
};
