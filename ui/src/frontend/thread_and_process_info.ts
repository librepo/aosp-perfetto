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

import {EngineProxy} from '../common/engine';
import {NUM, NUM_NULL, STR, STR_NULL} from '../common/query_result';

import {bool, num, sqlReference, timestamp} from './extra_values';
import {openProcessDetailsTab} from './process_details_tab';
import {ArgSetId, TPTimestamp, Upid, Utid} from './sql_types';
import {openThreadDetailsTab} from './thread_details_tab';
import {dict, Dict, value, Value} from './value';

// Interface definitions for process and thread-related information
// and functions to extract them from SQL.

// TODO(altimin): Current implementation ends up querying process and thread
// information separately for each thread. Given that there is a limited
// numer of threads and processes, it might be easier to fetch this information
// once when loading the trace and then just look it up synchronously.

export interface ProcessInfo {
  upid: Upid;
  pid?: number;
  name?: string;
  startTs?: TPTimestamp;
  endTs?: TPTimestamp;
  parentUpid?: Upid;
  uid?: number;
  androidAppId?: number;
  packageName?: string;
  versionCode?: number;
  cmdline?: string;
  argSetId?: ArgSetId;
}

export async function getProcessInfo(
    engine: EngineProxy, upid: Upid): Promise<ProcessInfo> {
  const it = (await engine.query(`
    SELECT 
      pid, 
      name, 
      start_ts as startTs,
      end_ts as endTs,
      parent_upid as parentUpid,
      uid,
      android_appid as androidAppId,
      cmdline,
      arg_set_id as argSetId
    FROM process
    WHERE upid = ${upid};
  `)).iter({
    pid: NUM,
    name: STR_NULL,
    startTs: NUM_NULL,
    endTs: NUM_NULL,
    parentUpid: NUM_NULL,
    uid: NUM_NULL,
    androidAppId: NUM_NULL,
    cmdline: STR_NULL,
    argSetId: NUM_NULL,
  });

  if (!it.valid()) {
    return {upid};
  }
  const result: ProcessInfo = {
    upid,
    pid: it.pid || undefined,
    name: it.name || undefined,
    startTs: (it.startTs || undefined) as TPTimestamp,
    endTs: (it.endTs || undefined) as TPTimestamp,
    parentUpid: (it.parentUpid || undefined) as Upid,
    uid: it.uid || undefined,
    androidAppId: it.androidAppId || undefined,
    cmdline: it.cmdline || undefined,
    argSetId: (it.argSetId || undefined) as ArgSetId,
  };

  if (it.pid === null) {
    return result;
  }
  result.pid = it.pid || undefined;

  if (it.uid === undefined) {
    return result;
  }

  const packageResult = await engine.query(`
                SELECT
                  package_name as packageName,
                  version_code as versionCode
                FROM package_list WHERE uid = ${it.uid};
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

function getDisplayName(name: string|undefined, id: number|undefined): string|
    undefined {
  if (name === undefined) {
    return id === undefined ? undefined : `${id}`;
  }
  return id === undefined ? name : `${name} ${id}`;
}

export function getProcessName(process: ProcessInfo): string {
  return getDisplayName(process.name, process.pid) ||
      `Process upid=${process.upid}`;
}

export function processReference(process?: ProcessInfo): Value|null {
  if (!process) {
    return null;
  }
  return value(getProcessName(process), {
    link: () => openProcessDetailsTab(process.upid),
  });
}

export async function processDetails(
    engine: EngineProxy, process: ProcessInfo): Promise<Dict> {
  const result: {[name: string]: Value|null} = {};

  const parentProcess = process.parentUpid !== undefined ?
      await getProcessInfo(engine, process.parentUpid) :
      undefined;
  result['pid'] = num(process.pid);
  result['Name'] = value(process.name);
  result['Parent process'] = processReference(parentProcess);
  result['Start time'] = timestamp(process.startTs);
  result['End time'] = timestamp(process.endTs);
  result['uid'] = num(process.uid);
  result['Android app id'] = num(process.androidAppId);
  result['Cmdline'] = value(process.cmdline);
  result['Package name'] = value(process.packageName);
  result['Version code'] = value(process.packageName);
  result['SQL id'] = sqlReference('process', process.upid);

  return dict(result);
}

export interface ThreadInfo {
  utid: Utid;
  tid?: number;
  name?: string;
  process?: ProcessInfo;
  startTs?: TPTimestamp;
  endTs?: TPTimestamp;
  isMainThread?: boolean;
}

export async function getThreadInfo(
    engine: EngineProxy, utid: Utid): Promise<ThreadInfo> {
  const it = (await engine.query(`
    SELECT
      tid,
      name,
      upid,
      start_ts as startTs,
      end_ts as endTs,
      is_main_thread as isMainThread
    FROM thread
    WHERE utid = ${utid};
  `)).iter({
    tid: NUM,
    name: STR_NULL,
    upid: NUM_NULL,
    startTs: NUM_NULL,
    endTs: NUM_NULL,
    isMainThread: NUM_NULL,
  });
  if (!it.valid()) {
    return {
      utid,
    };
  }
  const upid = it.upid as (Upid | null);
  return {
    utid,
    tid: it.tid,
    name: it.name || undefined,
    process: upid ? await getProcessInfo(engine, upid) : undefined,
    startTs: (it.startTs || undefined) as TPTimestamp,
    endTs: (it.endTs || undefined) as TPTimestamp,
    isMainThread: it.isMainThread !== null ? it.isMainThread !== 0 : undefined,
  };
}

export function getThreadName(thread: ThreadInfo): string {
  return getDisplayName(thread.name, thread.tid) ||
      `Thread utid=${thread.utid}`;
}

export function threadReference(thread?: ThreadInfo): Value|null {
  if (!thread) {
    return null;
  }
  return value(getThreadName(thread), {
    link: () => openThreadDetailsTab(thread.utid),
  });
}

export function threadDetails(thread: ThreadInfo): Dict {
  const result: {[name: string]: Value|null} = {};

  result['tid'] = num(thread.tid);
  result['Name'] = value(thread.name);
  result['Process'] = processReference(thread.process);
  result['Start time'] = timestamp(thread.startTs);
  result['End time'] = timestamp(thread.endTs);
  result['Is main thread'] = bool(thread.isMainThread);
  result['SQL id'] = sqlReference('thread', thread.utid);

  return dict(result);
}
