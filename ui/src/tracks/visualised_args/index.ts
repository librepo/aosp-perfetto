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

import { getArgsSetIdFromSliceId } from '../../common/query_helpers';
import { getArgsFromSQL } from '../../controller/args_parser';
import { Args, argsTreeMapToArgsV2, DetailsBlock } from '../../frontend/details';
import {assertExists} from '../../base/logging';
import {Actions, AddTrackArgs} from '../../common/actions';
import {Engine} from '../../common/engine';
import {PerfettoPlugin, PluginContext, plugins} from '../../common/plugin_api';
import {NUM} from '../../common/query_result';
import {InThreadTrackSortKey} from '../../common/state';
import {OnSliceOverArgs} from '../../frontend/base_slice_track';
import {fromPromise, fromValue, GenericDetailsPanel, LoadingValue} from '../../frontend/generic_details_panel';
import {globals} from '../../frontend/globals';
import {
  NamedSliceTrack,
  NamedSliceTrackTypes,
} from '../../frontend/named_slice_track';
import {PanelVNode} from '../../frontend/panel';
import {Slice} from '../../frontend/slice';
import {NewTrackArgs, Track} from '../../frontend/track';
import {TrackButton, TrackButtonAttrs} from '../../frontend/track_panel';

export const VISUALISED_ARGS_SLICE_TRACK_KIND = 'VisualisedArgsTrack';
export const VISUALISED_ARGS_PLUGIN_NAME = 'perfetto.VisualisedArgs';

interface VisualisedArgsTrackConfig {
  sqlTrackId: number;
  argName: string;
}

interface VisualisedArgsTrackTypes extends NamedSliceTrackTypes {
  config: VisualisedArgsTrackConfig;
  row: { arg_set_id: number} & NamedSliceTrackTypes['row'];
  slice: { arg_set_id: number} & NamedSliceTrackTypes['slice'];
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

  onSliceClick(args: OnSliceOverArgs<Slice>) {
    globals.makeSelection(Actions.selectPluginObject({
      plugin: VisualisedArgsPlugin.get(),
      selectionId: {
        sqlSliceId: args.slice.id,
        sqlTrackId: this.config.sqlTrackId,
        argName: this.config.argName,
        argValue: args.slice.title,
      }
    }));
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

interface SelectionId {
  sqlSliceId: number;
  sqlTrackId: number;
  argName: string;
  argValue: string;
}

interface Selection extends SelectionId {
  leftPanel?: LoadingValue<DetailsBlock>;
  rightPanel?: LoadingValue<DetailsBlock>;
}

interface VisualisedArgsPluginTypes {
  selectionId: SelectionId;
}

class VisualisedArgsPlugin implements
    PerfettoPlugin<VisualisedArgsPluginTypes> {
  readonly pluginId = VISUALISED_ARGS_PLUGIN_NAME;
  engine: Engine;

  visualisedArgs: {[argName: string]: ArgState} = {};

  static get(): VisualisedArgsPlugin {
    return assertExists(
        plugins[VISUALISED_ARGS_PLUGIN_NAME] as VisualisedArgsPlugin);
  }

  constructor(engine: Engine) {
    this.engine = engine;
  }

  private getSelectionArgs(id: SelectionId): Args {
    return [{
      name: 'Arg name',
      value: id.argName,
    }, {
      name: 'Arg value',
      value: id.argValue, 
    }, {
      name: 'Slice',
      value: {
        kind: 'GO_TO_BUTTON',
        action: () => {
          globals.dispatch(Actions.selectChromeSlice({
            id: id.sqlSliceId,
            trackId: globals.state.uiTrackIdByTraceTrackId[id.sqlTrackId],
            table: 'slice',
          }));
        },
        description: `Slice ID ${id.sqlSliceId}`,
      },
    }];
  }

  renderSelectionDetailsPanel(id: SelectionId): PanelVNode {
    const selection = id as Selection;
    selection.leftPanel = selection.leftPanel || fromValue({
        args: this.getSelectionArgs(id),
    });
    selection.rightPanel = selection.rightPanel || fromPromise((async () => {
        const argSetId = await getArgsSetIdFromSliceId(this.engine, 'slice', id.sqlSliceId); 
        if (argSetId === null) {
          return {
            args: [],
          }
        }
        return {
          args: argsTreeMapToArgsV2(await getArgsFromSQL(this.engine, argSetId)),
        }
      })());
    return m(GenericDetailsPanel, {
      key: 'current_selection',
      title: 'Arguments',
      leftPanel: selection.leftPanel,
      rightPanel: selection.rightPanel, 
    });
  }

  decideTracks() {
    return null;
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

function activate(ctx: PluginContext) {
  ctx.registerTrack(VisualisedArgsTrack);
  return new VisualisedArgsPlugin(ctx.engine);
}

export const plugin = {
  pluginId: VISUALISED_ARGS_PLUGIN_NAME,
  activate,
};
