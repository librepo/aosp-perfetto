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

import * as m from 'mithril';

import {Actions} from '../../common/actions';
import {EngineProxy} from '../../common/engine';
import {NUM, STR} from '../../common/query_result';
import {fromNs} from '../../common/time';
import {Anchor} from '../anchor';
import {globals} from '../globals';
import {focusHorizontalRange, verticalScrollToTrack} from '../scroll_helper';
import {SliceSqlId, TPTimestamp, Upid, Utid} from '../sql_types';
import {constraintsToQueryFragment, SQLConstraints} from '../sql_utils';
import {
  getProcessInfo,
  getThreadInfo,
  ProcessInfo,
  ThreadInfo,
} from '../thread_and_process_info';

export interface SliceDetails {
  id: SliceSqlId;
  name: string;
  ts: TPTimestamp;
  dur: number;
  trackId: number;
  thread?: ThreadInfo;
  process?: ProcessInfo;
}

async function getUtidAndUpid(
    engine: EngineProxy, trackId: number): Promise<{utid?: Utid, upid?: Upid}> {
  const columnInfo = (await engine.query(`
    WITH
       leafTrackTable AS (SELECT type FROM track WHERE id = ${trackId}),
       cols AS (
            SELECT name
            FROM pragma_table_info((SELECT type FROM leafTrackTable))
        )
    SELECT
       type as leafTrackTable,
      'upid' in cols AS hasUpid,
      'utid' in cols AS hasUtid
    FROM leafTrackTable
  `)).firstRow({hasUpid: NUM, hasUtid: NUM, leafTrackTable: STR});
  const hasUpid = columnInfo.hasUpid !== 0;
  const hasUtid = columnInfo.hasUtid !== 0;

  const result: {utid?: Utid, upid?: Upid} = {};

  if (hasUtid) {
    const utid = (await engine.query(`
        SELECT utid
        FROM ${columnInfo.leafTrackTable}
        WHERE id = ${trackId};
    `)).firstRow({
         utid: NUM,
       }).utid;
    result.utid = utid as Utid;
  } else if (hasUpid) {
    const upid = (await engine.query(`
        SELECT upid
        FROM ${columnInfo.leafTrackTable}
        WHERE id = ${trackId};
    `)).firstRow({
         upid: NUM,
       }).upid;
    result.upid = upid as Upid;
  }
  return result;
}

async function getSliceFromConstraints(
    engine: EngineProxy, constraints: SQLConstraints): Promise<SliceDetails[]> {
  const query = await engine.query(`
    SELECT
      id,
      name,
      ts,
      dur,
      track_id as trackId
    FROM slice
    ${constraintsToQueryFragment(constraints)}`);
  const it = query.iter({
    id: NUM,
    name: STR,
    ts: NUM,
    dur: NUM,
    trackId: NUM,
  });

  const result: SliceDetails[] = [];
  for (; it.valid(); it.next()) {
    const {utid, upid} = await getUtidAndUpid(engine, it.trackId);

    const thread: ThreadInfo|undefined =
        utid === undefined ? undefined : await getThreadInfo(engine, utid);
    const process: ProcessInfo|undefined = thread !== undefined ?
        thread.process :
        (upid === undefined ? undefined : await getProcessInfo(engine, upid));

    result.push({
      id: it.id as SliceSqlId,
      name: it.name,
      ts: it.ts as TPTimestamp,
      dur: it.dur,
      trackId: it.trackId,
      thread,
      process,
    });
  }
  return result;
}

export async function getSlice(
    engine: EngineProxy, id: SliceSqlId): Promise<SliceDetails|undefined> {
  const result = await getSliceFromConstraints(engine, {
    filters: [`id=${id}`],
  });
  if (result.length > 1) {
    throw new Error(`slice table has more than one row with id ${id}`);
  }
  if (result.length === 0) {
    return undefined;
  }
  return result[0];
}

interface SliceReferenceAttrs {
  readonly slice: SliceDetails;
  readonly text?: string;
}

export class SliceReference implements m.ClassComponent<SliceReferenceAttrs> {
  view(vnode: m.Vnode<SliceReferenceAttrs>) {
    return m(
        Anchor,
        {
          icon: 'open_in_new',
          onclick: () => {
            const slice = vnode.attrs.slice;
            const uiTrackId =
                globals.state.uiTrackIdByTraceTrackId[slice.trackId];
            if (uiTrackId === undefined) return;
            verticalScrollToTrack(uiTrackId, true);
            focusHorizontalRange(
                fromNs(slice.ts), fromNs(slice.ts + slice.dur));
            globals.makeSelection(Actions.selectChromeSlice(
                {id: slice.id, trackId: uiTrackId, table: 'slice'}));
          },
        },
        vnode.attrs.text ?? `Slice ${vnode.attrs.slice.id}`);
  }
}
