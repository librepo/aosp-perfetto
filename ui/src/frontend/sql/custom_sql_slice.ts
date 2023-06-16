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

import {Actions} from '../../common/actions';
import {EngineProxy} from '../../common/engine';
import {LONG, NUM} from '../../common/query_result';
import {TrackState} from '../../common/state';
import {TPDuration, TPTime} from '../../common/time';
import {Anchor} from '../anchor';
import {ChromeSliceDetailsTab} from '../chrome_slice_details_tab';
import {GenericSliceDetailsTabConfig} from '../generic_slice_details_tab';
import {globals} from '../globals';
import {scrollToTrackAndTs} from '../scroll_helper';
import {Icons} from '../semantic_icons';
import {CustomTableSliceSqlId} from '../sql_types';
import {constraintsToQueryFragment, SQLConstraints} from '../sql_utils';

export interface CustomTableSlice {
  // ID into a custom sql table.
  customTableSliceSqlId: CustomTableSliceSqlId;
  // Timestamp of the beginning of this slice in nanoseconds.
  ts: TPTime;
  // Duration of this slice in nanoseconds.
  dur: TPDuration;
}

export async function GetSqlSliceFromConstraints(
    engine: EngineProxy, constraints: SQLConstraints, tableName: string):
    Promise<CustomTableSlice[]> {
  const query = await engine.query(`
    SELECT
      id as customTableSliceSqlId,
      ts,
      dur as dur
    FROM ${tableName}
    ${constraintsToQueryFragment(constraints)}`);
  const it = query.iter({
    customTableSliceSqlId: NUM,
    ts: LONG,
    dur: LONG,
  });

  const result: CustomTableSlice[] = [];

  for (; it.valid(); it.next()) {
    result.push({
      customTableSliceSqlId: it.customTableSliceSqlId as CustomTableSliceSqlId,
      ts: it.ts,
      dur: it.dur,
    });
  }
  return result;
}

export async function getSqlSlice(
    engine: EngineProxy, id: number, tableName: string):
    Promise<CustomTableSlice|undefined> {
  const result = await GetSqlSliceFromConstraints(
      engine,
      {
        filters: [`id=${id}`],
      },
      tableName);
  if (result.length > 1) {
    throw new Error(`${tableName} table has more than one row with id ${id}`);
  }
  if (result.length === 0) {
    return undefined;
  }
  return result[0];
}

interface CustomTableSliceRefAttrs {
  id: CustomTableSliceSqlId;
  ts: TPTime;
  dur: TPDuration;
  // If not present, a placeholder name will be used.
  name: string;
  trackId: string|number;
  trackKind: string;
  chromeSliceTrackId?: string|number;
}
export class CustomTableSliceRef implements
    m.ClassComponent<CustomTableSliceRefAttrs> {
  view(vnode: m.Vnode<CustomTableSliceRefAttrs>) {
    return m(
        Anchor,
        {
          icon: Icons.UpdateSelection,
          onclick: () => {
            let trackToScroll: TrackState|undefined;
            for (const track of Object.values(globals.state.tracks)) {
              if (track.kind === vnode.attrs.trackKind &&
                  track.id === vnode.attrs.trackId) {
                trackToScroll = track;
              }
            }

            if (trackToScroll) {
              const trackSpec =
                  globals.state.customSqlTableTracks[vnode.attrs.trackId];
              // If this is a chrome slice, select accordingly.
              if (trackSpec.detailsPanelConfig.kind ==
                  ChromeSliceDetailsTab.kind) {
                const trackIdx = vnode.attrs.chromeSliceTrackId as number;
                const uiTrackId =
                    globals.state.uiTrackIdByTraceTrackId[trackIdx];
                if (uiTrackId === undefined) return;
                globals.makeSelection(Actions.selectChromeSlice(
                    {id: vnode.attrs.id, trackId: uiTrackId, table: 'slice'}));
              } else {
                const detailsPanelConfig =
                    structuredClone(trackSpec.detailsPanelConfig);
                (detailsPanelConfig.config as GenericSliceDetailsTabConfig).id =
                    vnode.attrs.id;
                globals.makeSelection(Actions.selectGenericSlice({
                  id: vnode.attrs.id,
                  sqlTableName: trackSpec.sqlTableName,
                  start: vnode.attrs.ts,
                  duration: vnode.attrs.dur,
                  trackId: vnode.attrs.trackId as string,
                  detailsPanelConfig: detailsPanelConfig,
                }));
              }
              scrollToTrackAndTs(trackToScroll.id, vnode.attrs.ts, true);
            }
          },
        },
        vnode.attrs.name,
    );
  }
}

export function customTableSliceRef(
    state: CustomTableSlice,
    name: string,
    trackId: string|number,
    trackKind: string,
    chromeSliceTrackId?: string|number): m.Child {
  return m(CustomTableSliceRef, {
    id: state.customTableSliceSqlId,
    ts: state.ts,
    dur: state.dur,
    name: name,
    trackId: trackId,
    trackKind: trackKind,
    chromeSliceTrackId: chromeSliceTrackId,
  });
}
