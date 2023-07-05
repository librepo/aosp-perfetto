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
import {TPDuration} from '../../common/time';
import {Anchor} from '../../frontend/anchor';
import {globals} from '../../frontend/globals';
import {scrollToTrackAndTs} from '../../frontend/scroll_helper';
import {Icons} from '../../frontend/semantic_icons';
import {asTPTimestamp, TPTimestamp} from '../../frontend/sql_types';
import {
  constraintsToQuerySuffix,
  SQLConstraints,
} from '../../frontend/sql_utils';

import {ScrollJankPluginState, ScrollJankTrackSpec} from './index';
import {ScrollJankV3Track} from './scroll_jank_v3_track';
import {
  TopLevelEventLatencyTrack,
} from './top_level_janky_event_latencies_track';

interface BasicSlice {
  // ID of slice.
  sliceId: number;
  // Timestamp of the beginning of this slice in nanoseconds.
  ts: TPTimestamp;
  // Duration of this slice in nanoseconds.
  dur: TPDuration;
}
async function getSlicesFromTrack(
    engine: EngineProxy,
    track: ScrollJankTrackSpec,
    constraints: SQLConstraints): Promise<BasicSlice[]> {
  const query = await engine.query(`
    SELECT
      id AS sliceId,
      ts,
      dur AS dur
    FROM ${track.sqlTableName}
    ${constraintsToQuerySuffix(constraints)}`);
  const it = query.iter({
    sliceId: NUM,
    ts: LONG,
    dur: LONG,
  });

  const result: BasicSlice[] = [];
  for (; it.valid(); it.next()) {
    result.push({
      sliceId: it.sliceId as number,
      ts: asTPTimestamp(it.ts),
      dur: it.dur,
    });
  }
  return result;
}

export type TopLevelJankSlice = BasicSlice;
export async function getTopLevelJankSlice(
    engine: EngineProxy, id: number): Promise<TopLevelJankSlice|undefined> {
  const track = ScrollJankPluginState.getInstance().getTrack(
      TopLevelEventLatencyTrack.kind);
  if (track == undefined) {
    throw new Error(
        `${TopLevelEventLatencyTrack.kind} track is not registered.`);
  }

  const slices = await getSlicesFromTrack(engine, track, {
    filters: [`id=${id}`],
  });
  return slices[0];
}

export type JankIntervalSlice = BasicSlice;
export async function getJankIntervalSlice(
    engine: EngineProxy, id: number): Promise<JankIntervalSlice|undefined> {
  const track =
      ScrollJankPluginState.getInstance().getTrack(ScrollJankV3Track.kind);
  if (track == undefined) {
    throw new Error(`${ScrollJankV3Track.kind} track is not registered.`);
  }

  const slices = await getSlicesFromTrack(engine, track, {
    filters: [`event_latency_id=${id}`],
  });
  return slices[0];
}

interface BasicScrollJankSliceRefAttrs {
  id: number;
  ts: TPTimestamp;
  dur: TPDuration;
  name: string;
  kind: string;
}

export class ScrollJankSliceRef implements
    m.ClassComponent<BasicScrollJankSliceRefAttrs> {
  view(vnode: m.Vnode<BasicScrollJankSliceRefAttrs>) {
    return m(
        Anchor,
        {
          icon: Icons.UpdateSelection,
          onclick: () => {
            const track =
                ScrollJankPluginState.getInstance().getTrack(vnode.attrs.kind);
            if (track == undefined) {
              throw new Error(`${vnode.attrs.kind} track is not registered.`);
            }

            globals.makeSelection(Actions.selectGenericSlice({
              id: vnode.attrs.id,
              sqlTableName: track.sqlTableName,
              start: vnode.attrs.ts,
              duration: vnode.attrs.dur,
              trackId: track.id,
              detailsPanelConfig: track.detailsPanelConfig,
            }));

            scrollToTrackAndTs(track.id, vnode.attrs.ts, true);
          },
        },
        vnode.attrs.name,
    );
  }
}

export function getSliceForTrack(
    state: BasicSlice, trackKind: string, name: string): m.Child {
  return m(ScrollJankSliceRef, {
    id: state.sliceId,
    ts: state.ts,
    dur: state.dur,
    name: name,
    kind: trackKind,
  });
}
