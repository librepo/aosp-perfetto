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

import m from 'mithril';

import {sqliteString} from '../base/string_utils';
import {Actions} from '../common/actions';
import {EngineProxy} from '../common/engine';
import {runQuery} from '../common/queries';
import {
  TPDuration,
  tpDurationToSeconds,
  TPTime,
  tpTimeToCode,
} from '../common/time';
import {Argument, convertArgsToTree} from '../controller/args_parser';

import {Anchor} from './anchor';
import {FlowPoint, globals, SliceDetails} from './globals';
import {PanelSize} from './panel';
import {runQueryInNewTab} from './query_result_tab';
import {verticalScrollToTrack} from './scroll_helper';
import {SlicePanel} from './slice_panel';
import {Button} from './widgets/button';
import {DetailsShell} from './widgets/details_shell';
import {Column, GridLayout} from './widgets/grid_layout';
import {MenuItem, PopupMenu2} from './widgets/menu';
import {Section} from './widgets/section';
import {SqlRef} from './widgets/sql_ref';
import {Tree, TreeNode} from './widgets/tree';
import {exists} from './widgets/utils';

interface ContextMenuItem {
  name: string;
  shouldDisplay(slice: SliceDetails): boolean;
  getAction(slice: SliceDetails): void;
}

const ITEMS: ContextMenuItem[] = [
  {
    name: 'Average duration',
    shouldDisplay: (slice: SliceDetails) => slice.name !== undefined,
    getAction: (slice: SliceDetails) => runQueryInNewTab(
        `SELECT AVG(dur) / 1e9 FROM slice WHERE name = '${slice.name!}'`,
        `${slice.name} average dur`,
        ),
  },
  {
    name: 'Binder by TXN',
    shouldDisplay: () => true,
    getAction: () => runQueryInNewTab(
        `SELECT IMPORT('android.binder');

         SELECT *
         FROM android_sync_binder_metrics_by_txn
         ORDER BY client_dur DESC`,
        'Binder by TXN',
        ),
  },
  {
    name: 'Binder call names',
    shouldDisplay: () => true,
    getAction: (slice: SliceDetails) => {
      const engine = getEngine();
      if (engine === undefined) return;
      runQuery(`SELECT IMPORT('android.binder');`, engine)
          .then(
              () => runQueryInNewTab(
                  `
                SELECT s.ts, s.dur, tx.aidl_name AS name, s.id
                FROM android_sync_binder_metrics_by_txn tx
                  JOIN slice s ON tx.binder_txn_id = s.id
                  JOIN thread_track ON s.track_id = thread_track.id
                  JOIN thread USING (utid)
                  JOIN process USING (upid)
                WHERE aidl_name IS NOT NULL
                  AND pid = ${slice.pid}
                  AND tid = ${slice.tid}`,
                  `Binder names (${slice.processName}:${slice.tid})`,
                  ));
    },
  },
  {
    name: 'Lock graph',
    shouldDisplay: (slice: SliceDetails) => slice.id !== undefined,
    getAction: (slice: SliceDetails) => runQueryInNewTab(
        `SELECT IMPORT('android.monitor_contention');
         DROP TABLE IF EXISTS FAST;
         CREATE TABLE FAST
         AS
         WITH slice_process AS (
         SELECT process.name, process.upid FROM slice
         JOIN thread_track ON thread_track.id = slice.track_id
         JOIN thread USING(utid)
         JOIN process USING(upid)
         WHERE slice.id = ${slice.id!}
         )
         SELECT *,
         IIF(blocked_thread_name LIKE 'binder:%', 'binder', blocked_thread_name)
          AS blocked_thread_name_norm,
         IIF(blocking_thread_name LIKE 'binder:%', 'binder', blocking_thread_name)
          AS blocking_thread_name_norm
         FROM android_monitor_contention_chain, slice_process
         WHERE android_monitor_contention_chain.upid = slice_process.upid;

         WITH
         R AS (
         SELECT
           id,
           dur,
           CAT_STACKS(blocked_thread_name_norm || ':' || short_blocked_method,
             blocking_thread_name_norm || ':' || short_blocking_method) AS stack
         FROM FAST
         WHERE parent_id IS NULL
         UNION ALL
         SELECT
         c.id,
         c.dur AS dur,
         CAT_STACKS(stack, blocking_thread_name_norm || ':' || short_blocking_method) AS stack
         FROM FAST c, R AS p
         WHERE p.id = c.parent_id
         )
         SELECT TITLE.process_name, EXPERIMENTAL_PROFILE(stack, 'duration', 'ns', dur) AS pprof
         FROM R, (SELECT process_name FROM FAST LIMIT 1) TITLE;`,
        'Lock graph',
        ),
  },
];

function getSliceContextMenuItems(slice: SliceDetails) {
  return ITEMS.filter((item) => item.shouldDisplay(slice));
}

function getEngine(): EngineProxy|undefined {
  const engineId = globals.getCurrentEngine()?.id;
  if (engineId === undefined) {
    return undefined;
  }
  const engine = globals.engines.get(engineId)?.getProxy('SlicePanel');
  return engine;
}

// Renders a key with a button to get dropdown things
function renderArgsKey(
    key: string|number, fullKey?: string, value?: string): m.Children {
  console.log(key, fullKey, value);
  const strKey = (typeof key === 'number') ? `[${key}]` : key;

  if (value === undefined && fullKey === undefined) {
    return strKey;
  } else {
    return m(
        PopupMenu2,
        {trigger: m(Anchor, {text: strKey, icon: 'arrow_drop_down'})},
        fullKey && m(MenuItem, {
          label: 'Copy full key',
          icon: 'content_copy',
          onclick: () => {
            navigator.clipboard.writeText(fullKey);
          },
        }),
        value && fullKey && m(MenuItem, {
          label: 'Find slices with same arg value',
          icon: 'search',
          onclick: () => {
            runQueryInNewTab(
                `
              select slice.*
              from slice
              join args using (arg_set_id)
              where key=${sqliteString(fullKey)} and display_value=${
                    sqliteString(value)}
          `,
                `Arg: ${sqliteString(fullKey)}=${sqliteString(value)}`);
          },
        }),
        value && fullKey && m(MenuItem, {
          label: 'Visualise argument values',
          icon: 'query_stats',
          onclick: () => {
            globals.dispatch(Actions.addVisualisedArg({argName: fullKey}));
          },
        }),
    );
  }
}

// async function getDestTrackId(sliceId: string): Promise<string> {
//   const trackIdQuery = `select track_id as trackId from slice
//   where slice_id = ${sliceId}`;
//   const result = await this.args.engine.query(trackIdQuery);
//   const trackIdTp = result.firstRow({trackId: NUM}).trackId;
//   // TODO(hjd): If we had a consistent mapping from TP track_id
//   // UI track id for slice tracks this would be unnecessary.
//   let trackId = '';
//   for (const track of Object.values(globals.state.tracks)) {
//     if (track.kind === SLICE_TRACK_KIND &&
//         (track.config as {trackId: number}).trackId === Number(trackIdTp)) {
//       trackId = track.id;
//       break;
//     }
//   }
//   return trackId;
// }

// Tries to convert args to some special value, otherwise just renders a string
function renderArgsValue(key: string|number, value: string): m.Children {
  if (key === 'destination slice id' && !isNaN(Number(value))) {
    return value;
    // Looks like a slice.
    // TODO(stevegolton): Render a slice link here.
    // return renderSliceLink(value);
    // const destTrackId = await getDestTrackId(value);
    // args.set(
    //     'Destination Slice',
    //     {kind: 'SLICE', trackId: destTrackId, sliceId: Number(value)});
  } else if (value.startsWith('http://') || value.startsWith('https://')) {
    // Looks like a web link
    return m(
        Anchor,
        {href: value, target: '_blank', icon: 'open_in_new', text: value});
  } else {
    // Nothing special - just render the arg as a string.
    return value;
  }
}

export function pojoToTreeNodes(args: Argument[]): m.Children {
  // TODO(stevegolton): Make things that look like links clickable..?
  return args.map(({key, path, value, children}) => {
    return m(
        TreeNode,
        {
          left: renderArgsKey(key, path, value),
          right: value && renderArgsValue(key, value),
        },
        children && pojoToTreeNodes(children),
    );
  });
}

interface Sliceish extends SliceDetails {
  ts: TPTime;
  dur: TPDuration;
  name: string;
}

function isSliceish(slice: SliceDetails): slice is Sliceish {
  return exists(slice.ts) && exists(slice.dur) && exists(slice.name);
}

export class ChromeSliceDetailsPanel extends SlicePanel {
  view() {
    const slice = globals.sliceDetails;
    if (isSliceish(slice)) {
      return m(
          DetailsShell,
          {
            title: 'Slice',
            subTitle: slice.name,
            buttons: this.renderContextButton(slice),
          },
          m(
              GridLayout,
              this.renderDetails(slice),
              m(
                  Column,
                  this.renderPrecedingFlows(slice),
                  this.renderFollowingFlows(slice),
                  this.renderArguments(slice),
                  ),
              ),
      );
    } else {
      return m(DetailsShell, {title: 'Slice', subTitle: 'Loading...'});
    }
  }

  private renderDetails(slice: Sliceish) {
    return m(
        Section,
        {title: 'Details'},
        m(Tree,
          m(TreeNode, {left: 'Name', right: slice.name}),
          m(TreeNode, {
            left: 'Category',
            right: !slice.category || slice.category === '[NULL]' ?
                'N/A' :
                slice.category,
          }),
          m(TreeNode, {
            left: 'Start time',
            right: tpTimeToCode(slice.ts - globals.state.traceTime.start),
          }),
          exists(slice.absTime) &&
              m(TreeNode, {left: 'Absolute Time', right: slice.absTime}),
          m(TreeNode, {
            left: 'Duration',
            right: this.computeDuration(slice.ts, slice.dur),
          }),
          this.renderThreadDuration(slice),
          Array.from(this.getProcessThreadDetails(slice))
              .map(
                  ([key, value]) =>
                      exists(value) && m(TreeNode, {left: key, right: value})),
          m(TreeNode, {
            left: 'SQL ID',
            right: m(SqlRef, {table: 'slice', id: slice.id}),
          }),
          slice.description &&
              Array.from(slice.description)
                  .map(
                      ([key, value]) => m(TreeNode, {left: key, right: value}),
                      )));
  }

  private renderThreadDuration(sliceInfo: Sliceish) {
    if (exists(sliceInfo.threadTs) && exists(sliceInfo.threadDur)) {
      // If we have valid thread duration, also display a percentage of
      // |threadDur| compared to |dur|.
      const ratio = tpDurationToSeconds(sliceInfo.threadDur) /
          tpDurationToSeconds(sliceInfo.dur);
      const threadDurFractionSuffix =
          sliceInfo.threadDur === -1n ? '' : ` (${(ratio * 100).toFixed(2)}%)`;
      return m(TreeNode, {
        left: 'Thread duration',
        right: this.computeDuration(sliceInfo.threadTs, sliceInfo.threadDur) +
            threadDurFractionSuffix,
      });
    } else {
      return undefined;
    }
  }

  private renderSliceLink(id: number, trackId: string, name: string) {
    return m(Anchor, {
      icon: 'call_made',
      text: name,
      onclick: () => {
        globals.makeSelection(
            Actions.selectChromeSlice({id, trackId, table: 'slice'}));
        // Ideally we want to have a callback to
        // findCurrentSelection after this selection has been
        // made. Here we do not have the info for horizontally
        // scrolling to ts.
        verticalScrollToTrack(trackId, true);
      },
    });
  }

  private renderPrecedingFlows(slice: Sliceish): m.Children {
    const flows = globals.connectedFlows;
    const inFlows = flows.filter(({end}) => end.sliceId === slice.id);

    if (inFlows.length > 0) {
      const isRunTask = slice.name === 'ThreadControllerImpl::RunTask' ||
          slice.name === 'ThreadPool_RunTask';

      return m(
          Section,
          {title: 'Preceding Flows'},
          m(
              Tree,
              inFlows.map(
                  ({begin, dur}) => this.renderFlow(begin, dur, !isRunTask)),
              ));
    } else {
      return null;
    }
  }

  private renderFollowingFlows(slice: Sliceish): m.Children {
    const flows = globals.connectedFlows;
    const outFlows = flows.filter(({begin}) => begin.sliceId === slice.id);

    if (outFlows.length > 0) {
      const isPostTask = slice.name === 'ThreadPool_PostTask' ||
          slice.name === 'SequenceManager PostTask';

      return m(
          Section,
          {title: 'Following Flows'},
          m(
              Tree,
              outFlows.map(
                  ({end, dur}) => this.renderFlow(end, dur, !isPostTask)),
              ));
    } else {
      return null;
    }
  }

  private renderFlow(
      flow: FlowPoint, dur: TPDuration,
      includeProcessName: boolean): m.Children {
    const sliceId = flow.sliceId;
    const trackId = globals.state.uiTrackIdByTraceTrackId[flow.trackId];
    const description = flow.sliceChromeCustomName === undefined ?
        flow.sliceName :
        flow.sliceChromeCustomName;
    const sliceLink = this.renderSliceLink(sliceId, trackId, description);
    const threadName = includeProcessName ?
        `${flow.threadName} (${flow.processName})` :
        flow.threadName;
    return m(
        TreeNode,
        {left: 'Flow'},
        m(TreeNode, {left: 'Slice', right: sliceLink}),
        m(TreeNode, {left: 'Delay', right: tpTimeToCode(dur)}),
        m(TreeNode, {left: 'Thread', right: threadName}),
    );
  }

  private renderArguments(slice: Sliceish): m.Children {
    if (slice.args) {
      const tree = convertArgsToTree(slice.args);
      return m(Section, {title: 'Arguments'}, m(Tree, pojoToTreeNodes(tree)));
    } else {
      return undefined;
    }
  }

  private renderContextButton(sliceInfo: SliceDetails): m.Children {
    const contextMenuItems = getSliceContextMenuItems(sliceInfo);
    if (contextMenuItems.length > 0) {
      const trigger = m(Button, {
        minimal: true,
        label: 'Contextual Options',
      });
      return m(
          PopupMenu2,
          {trigger},
          contextMenuItems.map(
              ({name, getAction}) =>
                  m(MenuItem, {label: name, onclick: getAction})),
      );
    } else {
      return undefined;
    }
  }


  renderCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize) {}
}
