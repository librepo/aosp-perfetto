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

import {Engine} from '../common/engine';
import {NUM, NUM_NULL, STR, STR_NULL} from '../common/query_result';
import {fromNs, timeToCode, toNs} from '../common/time';

import {ArgsDict, argsDict, ArgValue, stringValue} from './details';
import {globals} from './globals';
import {getDisplayName} from './slice_panel';

type ThreadInfo = {
  utid: number,
  upid?: number,
  tid?: number,
  threadName?: string,
};

async function getThreadInfo(
    engine: Engine, utid: number): Promise<ThreadInfo> {
  const threadInfo = (await engine.query(`
        SELECT tid, name, upid
        FROM thread
        WHERE utid = ${utid};
    `)).firstRow({tid: NUM, name: STR_NULL, upid: NUM_NULL});
  return {
    utid,
    upid: threadInfo.upid || undefined,
    tid: threadInfo.tid,
    threadName: threadInfo.name || undefined,
  };
}

type ProcessInfo = {
  upid: number;
  pid?: number;
  processName?: string;
  uid?: number;
  packageName?: string;
  versionCode?: number;
};

async function getProcessInfo(
    engine: Engine, upid: number): Promise<ProcessInfo> {
  const processInfo = (await engine.query(`
              SELECT pid, name, uid FROM process WHERE upid = ${upid};
            `)).firstRow({pid: NUM, name: STR_NULL, uid: NUM_NULL});
  const result: ProcessInfo = {
    upid,
    pid: processInfo.pid || undefined,
    processName: processInfo.name || undefined,
  };

  if (processInfo.pid === null) {
    return result;
  }
  result.pid = processInfo.pid || undefined;

  const packageResult = await engine.query(`
                SELECT
                  package_name as packageName,
                  version_code as versionCode
                FROM package_list WHERE uid = ${processInfo.uid};
              `);
  // The package_list table is not populated in some traces so we need to
  // check if the result has returned any rows.
  if (packageResult.numRows() > 0) {
    const packageDetails = packageResult.firstRow({
      packageName: STR,
      versionCode: NUM,
    });
    result.packageName = packageDetails.packageName;
    result.versionCode = packageDetails.versionCode || undefined;
  }
  return result;
}

async function getUtidAndUpid(
    engine: Engine, trackId: number): Promise<{utid?: number, upid?: number}> {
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

  const result: {utid?: number, upid?: number} = {};

  if (hasUtid) {
    const utid = (await engine.query(`
        SELECT utid
        FROM ${columnInfo.leafTrackTable}
        WHERE id = ${trackId};
    `)).firstRow({
         utid: NUM,
       }).utid;
    result.utid = utid;
  } else if (hasUpid) {
    const upid = (await engine.query(`
        SELECT upid
        FROM ${columnInfo.leafTrackTable}
        WHERE id = ${trackId};
    `)).firstRow({
         upid: NUM,
       }).upid;
    result.upid = upid;
  }
  return result;
}

function computeDuration(ts: number, dur: number): string {
  return toNs(dur) === -1 ?
      `${globals.state.traceTime.endSec - ts} (Did not end)` :
      timeToCode(dur);
};

export type SliceDetails = {
  sliceId?: number;
  category?: string;
  name?: string;
  ts?: number;
  absTime?: string;
  dur?: number;
  threadDur?: number;
  thread?: ThreadInfo;
  process?: ProcessInfo;
  sqlTableName?: string;
};

export async function getSliceDetails(
    engine: Engine, sliceId: number, sqlTableName: string): Promise<SliceDetails> {
  const result = await engine.query(` 
select
  *,
  ABS_TIME_STR(ts) as absTime
from ${sqlTableName}
where id=${sliceId}
  `);

  let ts = undefined;
  let absTime = undefined;
  let dur = undefined;
  let name = undefined;
  let category = undefined;
  let threadDur = undefined;
  let trackId: number|undefined = undefined;

  const rowIter = result.iter({});

  // We select all columns from the leafTable to ensure that we include
  // additional fields from the child tables (like `thread_dur` from
  // `thread_slice` or `frame_number` from `frame_slice`).
  // However, this also includes some basic columns (especially from `slice`)
  // that are not interesting (i.e. `arg_set_id`, which has already been used
  // to resolve and show the arguments) and should not be shown to the user.
  const ignoredColumns = [
    'type',
    'depth',
    'parent_id',
    'stack_id',
    'parent_stack_id',
    'arg_set_id',
    'thread_instruction_count',
    'thread_instruction_delta',
    'thread_ts',
  ];

  const additionalRows: {[name: string]: string} = {};

  for (const k of result.columns()) {
    const v = rowIter.get(k);
    switch (k) {
      case 'id':
        break;
      case 'ts':
        ts = fromNs(Number(v)) - globals.state.traceTime.startSec;
        break;
      case 'absTime':
        if (v) absTime = `${v}`;
        break;
      case 'name':
        name = `${v}`;
        break;
      case 'dur':
        dur = fromNs(Number(v));
        break;
      case 'thread_dur':
        threadDur = fromNs(Number(v));
        break;
      case 'category':
      case 'cat':
        category = `${v}`;
        break;
      case 'track_id':
        trackId = Number(v);
        break;
      default:
        if (!ignoredColumns.includes(k)) {
          additionalRows[k] = `${v}`;
        }
    }
  }

  const details: SliceDetails = {
    sliceId,
    name,
    category,
    ts,
    absTime,
    dur,
    threadDur,
  };

  if (trackId !== undefined) {
    const {utid, upid} = await getUtidAndUpid(engine, trackId);
    if (utid) {
      details.thread = await getThreadInfo(engine, utid);
    }
    if (upid) {
      details.process = await getProcessInfo(engine, upid);
    }
  }

  return details;
}

export function renderSliceDetails(details: SliceDetails): ArgsDict {
  const args: {[name: string]: ArgValue} = {};
  const setArg = (name: string, value: string|undefined) => {
    if (value) {
      args[name] = stringValue(value);
    }
  };

  setArg('Name', name);
  setArg('Category', details.category);
  setArg('Start time', details.ts ? timeToCode(details.ts) : undefined);
  setArg('Absolute time', details.absTime);
  setArg('Duration', details.ts && details.dur ? computeDuration(details.ts, details.dur) : undefined);
  setArg('Thread duration', details.threadDur ? timeToCode(details.threadDur) : undefined);

  if (details.thread) {
    setArg('Thread', getDisplayName(details.thread.threadName, details.thread.tid));
  }
  if (details.process) {
      setArg(
          'Process', getDisplayName(details.process.processName, details.process.pid));
      setArg('User ID', details.process.uid ? String(details.process.uid) : undefined);
      setArg('Package name', details.process.packageName);
      setArg(
          'Version code',
          details.process.versionCode ? String(details.process.versionCode) :
                                    undefined);
  }

  setArg('Slice ID', `${details.sliceId}`);
  setArg('SQL table name', details.sqlTableName);

  return argsDict(args);
}
