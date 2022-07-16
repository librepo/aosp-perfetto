import {v4 as uuidv4} from 'uuid';

import { assertExists } from "../../base/logging";
import { PerfettoPlugin, PluginContext, plugins, DecideTracksResult } from "../../common/plugin_api";
import { Engine } from "../../common/engine";
import { NULL_TRACK_KIND } from '../null_track';
import { PrimaryTrackSortKey } from '../../common/state';
import { Actions } from '../../common/actions';
import { GenericSliceTrack } from '../generic_slice_track';
import { NewTrackArgs } from '../../frontend/track';
import { OnSliceOverArgs } from '../../frontend/base_slice_track';
import { Slice } from '../../frontend/slice';
import { globals } from '../../frontend/globals';

const CHROME_USER_ACTIONS_NAME = 'perfetto.ChromeUserActions'; 

class ChromeUserActionsTrack extends GenericSliceTrack {
  static readonly kind = 'ChromeUserActionsTrack';

  static create(args: NewTrackArgs) {
    return new ChromeUserActionsTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
  }

  async initSqlTable(tableName: string): Promise<void> {
    await this.engine.query(`
    create view ${tableName} as
    select ts, dur, row_number() over () as id, 0 as depth, name
    from chrome_omnibox_focus
    `);
  }

  onSliceClick(args: OnSliceOverArgs<Slice>) {
    globals.makeSelection(Actions.selectPluginObject({
      plugin: ChromeUserActionsPlugin.get(),
      selectionId: {
        sqlSliceId: args.slice.id,
      },
    }));
  }
}

type SelectionId = {
  sqlSliceId: number;
};

type ChromeUserActionsTypes = {
  selectionId: SelectionId;
};

class ChromeUserActionsPlugin implements PerfettoPlugin<ChromeUserActionsTypes> {
  readonly pluginId = CHROME_USER_ACTIONS_NAME;
  engine: Engine;

  constructor(engine: Engine) {
    this.engine = engine;
  }

  static get(): ChromeUserActionsPlugin {
    return assertExists(
      plugins[CHROME_USER_ACTIONS_NAME] as ChromeUserActionsPlugin);
  }

  renderSelectionDetailsPanel(_id: any): null {
    return null;
  }

  async decideTracks(): Promise<DecideTracksResult> {
    await this.engine.query(`
      create view chrome_omnibox_focus as
      with 
      omnibox_focus as (
        select 
          extract_arg(arg_set_id, 'debug.state') as state,
          slice_id,
          track_id,
          ts,
          dur,
          (row_number() over ()) as idx
        from slice
        where name='OmniboxEditModel::SetFocusState'
      ),
      enabled_state as (
        select 
          'Omnibox focused' as name,
          s1.ts as ts,
          s2.ts-s1.ts as dur,
          s1.slice_id as begin_slice_id,
          s1.track_id as begin_track_id,
          s2.slice_id as end_slice_id,
          s2.track_id as end_track_id
        from omnibox_focus s1 
        join omnibox_focus s2 on s2.idx=s1.idx+1 
        where s1.state=1
      )
      select * from enabled_state;
    `);

    const result: DecideTracksResult = {
      tracksToAdd: [],
      trackGroupToAdd: [],
    };
    
    const trackGroup = uuidv4();
    const summaryTrackId = uuidv4();
    result.tracksToAdd.push({
          id: summaryTrackId,
          engineId: this.engine.id,
          kind: NULL_TRACK_KIND,
          trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
          name: `Chrome User Actions`,
          trackGroup: undefined,
          config: {},
        });
		result.trackGroupToAdd.push(Actions.addTrackGroup({
			engineId: this.engine.id,
			summaryTrackId: summaryTrackId,
			name: `Chrome User Actions`,
			id: trackGroup,
			collapsed: false,
		}));
		result.tracksToAdd.push({
			id: summaryTrackId,
			engineId: this.engine.id,
			kind: ChromeUserActionsTrack.kind,
			trackSortKey: PrimaryTrackSortKey.ORDINARY_TRACK,
			name: `Omnibox`,
			trackGroup,
			config: {},
		});

    return result;
  }
}

function activate(ctx: PluginContext) {
  ctx.registerTrack(ChromeUserActionsTrack);
  return new ChromeUserActionsPlugin(ctx.engine);
}

export const plugin = {
  pluginId: CHROME_USER_ACTIONS_NAME,
  activate,
}
