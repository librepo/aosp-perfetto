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

import m from 'mithril';

import {sqliteString} from '../../base/string_utils';
import {Actions} from '../../common/actions';
import {
  BaseCounterTrack,
  YScaleOptions,
} from '../../frontend/base_counter_track';
import {CloseTrackButton} from '../../frontend/close_track_button';
import {globals} from '../../frontend/globals';
import {NewTrackArgs} from '../../frontend/track';

export function addActiveCPUCountTrack(cpuType?: string) {
  const cpuTypeName = cpuType === undefined ? '' : ` ${cpuType} `;
  globals.dispatch(Actions.addDynamicTrack({
    kind: ActiveCPUCountTrack.kind,
    name: `Active ${cpuTypeName}CPU count`,
    config: {
      cpuType,
    },
  }));
}

interface ActiveCPUCountTrackConfig {
  cpuType?: string;
}

export class ActiveCPUCountTrack extends
    BaseCounterTrack<ActiveCPUCountTrackConfig> {
  static readonly kind = 'dev.perfetto.Sched.ActiveCPUCount';

  static create(args: NewTrackArgs) {
    return new ActiveCPUCountTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  getTrackShellButtons(): m.Children {
    return [m(CloseTrackButton, {
      trackId: this.trackId,
    })];
  }

  protected getYScaleOptions(): YScaleOptions {
    return {
      boundaries: 'strict',
      range: 'viewport',
    };
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sourceTable = this.config.cpuType === undefined ?
        'active_cpu_count' :
        `active_cpu_count_for_core_type(${sqliteString(this.config.cpuType)})`;
    await this.engine.query(`
      include perfetto module common.sched;
      create view ${tableName} as
      select
        ts,
        active_cpu_count as value
      from ${sourceTable};
    `);
  }
}
