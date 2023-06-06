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

import {NamedSliceTrack, NamedSliceTrackTypes} from './named_slice_track';
import {NewTrackArgs, Track} from './track';
import {Selection} from '../common/state';
import {OnSliceClickArgs} from './base_slice_track';
import {globals} from './globals';
import {Actions} from '../common/actions';
import {SqlObjectDetailsTabConfig} from './details_panel';

export interface CustomSqlTrackTypes extends NamedSliceTrackTypes {
  config: {
    tableDefConfig: {
      // Modules from stdlib that can be imported.
      imports?: string[];
      // Metrics that can be executed using RUN_METRIC.
      metrics?: string[];
      // Table definition
      sql: string;
    };
    detailsPanelConfig?: {
      kind: string,
      config: SqlObjectDetailsTabConfig
    };
  }
}

export class CustomSqlTrack extends NamedSliceTrack<CustomSqlTrackTypes> {
  createdModels = false;

  static create(args: NewTrackArgs): Track {
    return new CustomSqlTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string) {
    if (this.createdModels) {
      return;
    }

    if (this.config.tableDefConfig.imports !== undefined) {
      for (const stdlibImport of this.config.tableDefConfig.imports) {
        await this.engine.query(`SELECT IMPORT('${stdlibImport}');`);
      }
    }

    if (this.config.tableDefConfig.metrics !== undefined) {
      for (const metric of this.config.tableDefConfig.metrics) {
        await this.engine.query(`SELECT RUN_METRIC('${metric}');`);
      }
    }

    const sql = `CREATE VIEW ${tableName} AS ${this.config.tableDefConfig.sql}`;
    await this.engine.query(sql);
    this.createdModels = true;
  }

  isSelectionHandled(selection: Selection) {
    if (selection.kind !== 'BASIC_SQL_OBJECT') {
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

    globals.dispatch(Actions.selectBasicSqlObjectSlice({
      id: args.slice.id,
      sqlTableName: this.tableName,
      start: args.slice.start,
      duration: args.slice.duration,
      trackId: this.trackId,
      detailsPanelConfig: this.config.detailsPanelConfig,
    }));
  }
}
