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
import {v4 as uuidv4} from 'uuid';

import {assertExists} from '../../base/logging';
import {Actions, AddTrackArgs} from '../../common/actions';
import {Engine} from '../../common/engine';
import {PerfettoPlugin, plugins} from '../../common/plugin_api';
import {NUM} from '../../common/query_result';
import {InThreadTrackSortKey} from '../../common/state';
import {globals} from '../../frontend/globals';
import {
  NamedSliceTrack,
  NamedSliceTrackTypes,
} from '../../frontend/named_slice_track';
import {NewTrackArgs, Track} from '../../frontend/track';
import {TrackButton, TrackButtonAttrs} from '../../frontend/track_panel';
import {trackRegistry} from '../../frontend/track_registry';

export {Data} from '../chrome_slices';

export const VISUALISED_ARGS_SLICE_TRACK_KIND = 'VisualisedArgsTrack';

interface VisualisedArgsTrackConfig {
  sqlTrackId: number;
  argName: string;
}

interface VisualisedArgsTrackTypes extends NamedSliceTrackTypes {
  config: VisualisedArgsTrackConfig;
}

function escapeArgName(argName: string) {
  return argName.replace(/\./g, '_');
}

function getTableName(argName: string) {
  return `__arg_visualisation_helper_${escapeArgName(argName)}_slice`;
}

class VisualisedArgsTrack extends NamedSliceTrack<VisualisedArgsTrackTypes> {
  static readonly kind = VISUALISED_ARGS_SLICE_TRACK_KIND;
  static create(args: NewTrackArgs): Track {
    return new VisualisedArgsTrack(args);
  }

  async initSqlTable(tableName: string) {
    await this.engine.query(`
    create view ${tableName} as
    select ts, dur, id, depth, name as name
    from ${getTableName(this.config.argName)}
    where track_id = ${this.config.sqlTrackId}
    `);
  }

  getFont() {
    return 'italic 11px Roboto';
  }

  getTrackShellButtons(): Array<m.Vnode<TrackButtonAttrs>> {
    const config = this.config;
    const buttons: Array<m.Vnode<TrackButtonAttrs>> = [];
    buttons.push(m(TrackButton, {
      action: () => {
        VisualisedArgsPlugin.get().closeArg(config.argName);
      },
      i: 'close',
      tooltip: 'Close',
      showButton: true,
    }));
    return buttons;
  }
}

export function visualiseArg(argName: string) {
  const data = VisualisedArgsPlugin.get().visualisedArgs;
  if (data[argName] !== undefined) return;
  data[argName] = {
    uiTracks: [],
  };
  VisualisedArgsPlugin.get().createTracksForArg(argName);
}

type ArgState = {
  uiTracks: string[],
}

class VisualisedArgsPlugin implements PerfettoPlugin {
  static readonly pluginId = 'perfetto.VisualisedArgs';
  engine: Engine;

  visualisedArgs: {[argName: string]: ArgState} = {};

  static get(): VisualisedArgsPlugin {
    return assertExists(
        plugins[VisualisedArgsPlugin.pluginId] as VisualisedArgsPlugin);
  }

  constructor(engine: Engine) {
    this.engine = engine;
  }

  async closeArg(argName: string) {
    const argState = this.visualisedArgs[argName];
    if (argState === undefined) return;
    await this.engine.query(`drop table if exists ${getTableName(argName)}`);
    globals.dispatch(
        Actions.removeVisualisedArgTracks({trackIds: argState.uiTracks}));
    delete this.visualisedArgs[argName];
  }

  async createTracksForArg(argName: string) {
    const tableName = getTableName(argName);
    const result = await this.engine.query(`
        drop table if exists ${tableName};

        create table ${tableName} as
        with slice_with_arg as (
          select
            slice.id,
            slice.track_id,
            slice.ts,
            slice.dur,
            NULL as cat,
            args.display_value as name
          from slice
          join args using (arg_set_id)
          where args.key='${argName}'
        )
        select
          *,
          (select count()
           from ancestor_slice(s1.id) s2
           join slice_with_arg s3 on s2.id=s3.id
          ) as depth
        from slice_with_arg s1
        order by id;

        select
          track_id as sqlTrackId,
          max(depth) as maxDepth
        from ${tableName}
        group by track_id;
    `);

    // If the user has closed the arg while the query was running,
    // do nothing.
    const state = this.visualisedArgs[argName];
    if (state === undefined) return;

    const tracksToAdd: AddTrackArgs[] = [];
    const it = result.iter({'sqlTrackId': NUM, 'maxDepth': NUM});
    for (; it.valid(); it.next()) {
      const track =
          globals.state
              .tracks[globals.state.uiTrackIdByTraceTrackId[it.sqlTrackId]];
      const utid = (track.trackSortKey as {utid?: number}).utid;
      const id = uuidv4();
      state.uiTracks.push(id);
      tracksToAdd.push({
        id,
        trackGroup: track.trackGroup,
        engineId: this.engine.id,
        kind: VISUALISED_ARGS_SLICE_TRACK_KIND,
        name: argName,
        trackSortKey: utid === undefined ?
            track.trackSortKey :
            {utid, priority: InThreadTrackSortKey.VISUALISED_ARGS_TRACK},
        config: {
          sqlTrackId: it.sqlTrackId,
          argName,
        },
      });
    }

    globals.dispatch(Actions.addTracks({tracks: tracksToAdd}));
    globals.dispatch(Actions.sortThreadTracks({}));
  }
}

function activate(engine: Engine) {
  trackRegistry.register(VisualisedArgsTrack);
  return new VisualisedArgsPlugin(engine);
}

export const plugin = {
  pluginId: 'perfetto.VisualisedArgs',
  activate,
};
