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

import {Actions} from '../../../common/actions';
import {EngineProxy} from '../../../common/engine';
import {LONG, NUM} from '../../../common/query_result';
import {TPDuration, TPTime} from '../../../common/time';
import {ScrollJankPluginState} from '../../../tracks/scroll_jank';
import {
  EventLatencyTrack,
} from '../../../tracks/scroll_jank/event_latency_track';
import {Anchor} from '../../anchor';
import {globals} from '../../globals';
import {scrollToTrackAndTs} from '../../scroll_helper';
import {Icons} from '../../semantic_icons';
import {EventLatencySliceSqlId} from '../../sql_types';

export interface EventLatencySlice {
  // ID into a custom sql table.
  sliceId: EventLatencySliceSqlId;
  // Timestamp of the beginning of this slice in nanoseconds.
  ts: TPTime;
  // Duration of this slice in nanoseconds.
  dur: TPDuration;
}

export async function getEventLatencySlice(
    engine: EngineProxy, id: number): Promise<EventLatencySlice|undefined> {
  const eventLatencyTrack =
      ScrollJankPluginState.getInstance().getTrack(EventLatencyTrack.kind);
  if (eventLatencyTrack == undefined) {
    throw new Error(`${EventLatencyTrack.kind} track is not registered.`);
  }

  const query = await engine.query(`
    SELECT
      id as sliceId,
      ts,
      dur as dur
    FROM ${eventLatencyTrack.sqlTableName}
    WHERE id=${id}`);
  const it = query.iter({
    sliceId: NUM,
    ts: LONG,
    dur: LONG,
  });

  const result: EventLatencySlice[] = [];

  for (; it.valid(); it.next()) {
    result.push({
      sliceId: it.sliceId as EventLatencySliceSqlId,
      ts: it.ts,
      dur: it.dur,
    });
  }

  if (result.length > 1) {
    throw new Error(`${
        eventLatencyTrack.sqlTableName} table has more than one row with id ${
        id}`);
  }
  if (result.length === 0) {
    return undefined;
  }
  return result[0];
}

interface EventLatencySliceRefAttrs {
  id: EventLatencySliceSqlId;
  ts: TPTime;
  // If not present, a placeholder name will be used.
  name: string;
  chromeSliceTrackId?: string|number;
}
export class EventLatencySliceRef implements
    m.ClassComponent<EventLatencySliceRefAttrs> {
  view(vnode: m.Vnode<EventLatencySliceRefAttrs>) {
    return m(
        Anchor,
        {
          icon: Icons.UpdateSelection,
          onclick: () => {
            const eventLatencyTrack =
                ScrollJankPluginState.getInstance().getTrack(
                    EventLatencyTrack.kind);
            if (eventLatencyTrack == undefined) {
              throw new Error(
                  `${EventLatencyTrack.kind} track is not registered.`);
            }

            const trackIdx = vnode.attrs.chromeSliceTrackId as number;
            const uiTrackId = globals.state.uiTrackIdByTraceTrackId[trackIdx];
            if (uiTrackId === undefined) return;
            globals.makeSelection(Actions.selectChromeSlice(
                {id: vnode.attrs.id, trackId: uiTrackId, table: 'slice'}));
            scrollToTrackAndTs(
                ScrollJankPluginState.getInstance().getUiTrackId(
                    EventLatencyTrack.kind),
                vnode.attrs.ts,
                true);
          },
        },
        vnode.attrs.name,
    );
  }
}

export function eventLatencySlice(
    state: EventLatencySlice, name: string, chromeSliceTrackId?: string|number):
    m.Child {
  return m(EventLatencySliceRef, {
    id: state.sliceId,
    ts: state.ts,
    name: name,
    chromeSliceTrackId: chromeSliceTrackId,
  });
}
