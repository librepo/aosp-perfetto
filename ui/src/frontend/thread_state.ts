// Copyright (C) 2023 The Android Open Source Project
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

import {Actions} from '../common/actions';
import {EngineProxy} from '../common/engine';
import {
  LONG,
  NUM,
  NUM_NULL,
  STR_NULL,
  LONG_NULL,
} from '../common/query_result';
import {translateState} from '../common/thread_state';
import {fromNs, timeToCode} from '../common/time';

import {copyToClipboard} from './clipboard';
import {globals} from './globals';
import {menuItem} from './popup_menu';
import {scrollToTrackAndTs} from './scroll_helper';
import {
  asUtid,
  asThreadStateSqlId,
  asTPTimestamp,
  SchedSqlId,
  ThreadStateSqlId,
  timestampFromNanos,
  toTraceTime,
  TPTimestamp,
  Utid,
} from './sql_types';
import {
  constraintsToQueryFragment,
  fromNumNull,
  SQLConstraints,
} from './sql_utils';
import {
  getProcessName,
  getThreadInfo,
  getThreadName,
  ThreadInfo,
} from './thread_and_process_info';
import {dict, Dict, maybeValue, Value, value} from './value';

// Representation of a single thread state object, corresponding to
// a row for the |thread_slice| table.
export interface ThreadState {
  // Id into |thread_state| table.
  threadStateSqlId: ThreadStateSqlId;
  // Id of the corresponding entry in the |sched| table.
  schedSqlId?: SchedSqlId;
  // Timestamp of the beginning of this thread state in nanoseconds.
  ts: TPTimestamp;
  // Duration of this thread state in nanoseconds.
  dur: number;
  // CPU id if this thread state corresponds to a thread running on the CPU.
  cpu?: number;
  // Human-readable name of this thread state.
  state: string;
  blockedFunction?: string;

  thread?: ThreadInfo;
  wakerThreadInfo?: WakerThreadInfo;
}

interface WakerThreadInfo {
  // Id of the waker in |thread_state| table.
  wakerThreadStateSqlId?: ThreadStateSqlId;
  // Timestamp of the the beginning of this waker thread state in nanoseconds.
  wakerThreadStateTs?: TPTimestamp;
  // Waker thread info.
  wakerThread: ThreadInfo;
}

// Gets a list of thread state objects from Trace Processor with given
// constraints.
export async function getThreadStateFromConstraints(
    engine: EngineProxy, constraints: SQLConstraints): Promise<ThreadState[]> {
  const query = await engine.query(`
    SELECT
    out_thread_state.id as threadStateSqlId,
      (select sched.id
        from sched
        where sched.ts=out_thread_state.ts and sched.utid=out_thread_state.utid
        limit 1
       ) as schedSqlId,
      ts,
      out_thread_state.dur as dur,
      out_thread_state.cpu as cpu,
      state,
      out_thread_state.blocked_function as blockedFunction,
      io_wait as ioWait,
      out_thread_state.utid as utid,
      waker_utid as wakerUtid,
      iif(waker_utid = null, null, (
        select id
          from thread_state
          where utid = out_thread_state.waker_utid
            and ts <= out_thread_state.ts order by ts DESC limit 1)
      ) as wakerThreadStateId,
      iif(waker_utid = null, null, (
        select ts
          from thread_state
          where utid = out_thread_state.waker_utid
            and ts <= out_thread_state.ts order by ts DESC limit 1)
      ) as wakerThreadThreadTs
    FROM thread_state as out_thread_state
    ${constraintsToQueryFragment(constraints)}`);
  const it = query.iter({
    threadStateSqlId: NUM,
    schedSqlId: NUM_NULL,
    ts: LONG,
    dur: NUM,
    cpu: NUM_NULL,
    state: STR_NULL,
    blockedFunction: STR_NULL,
    ioWait: NUM_NULL,
    utid: NUM,
    wakerUtid: NUM_NULL,
    wakerThreadStateId: NUM_NULL,
    wakerThreadThreadTs: LONG_NULL,
  });

  const result: ThreadState[] = [];

  for (; it.valid(); it.next()) {
    const ioWait = it.ioWait === null ? undefined : it.ioWait > 0;
    const wakerUtid = asUtid(it.wakerUtid || undefined);

    let wakerThreadInfo: WakerThreadInfo|undefined = undefined;
    if (wakerUtid) {
      wakerThreadInfo = {
        wakerThreadStateSqlId: asThreadStateSqlId(
          it.wakerThreadStateId ?? undefined),
        wakerThreadStateTs: asTPTimestamp(it.wakerThreadThreadTs ?? undefined),
        wakerThread: await getThreadInfo(engine, wakerUtid),
      };
    }

    // TODO(altimin): Consider fetcing thread / process info using a single
    // query instead of one per row.
    result.push({
      threadStateSqlId: it.threadStateSqlId as ThreadStateSqlId,
      schedSqlId: fromNumNull(it.schedSqlId) as (SchedSqlId | undefined),
      ts: timestampFromNanos(it.ts),
      dur: it.dur,
      cpu: fromNumNull(it.cpu),
      state: translateState(it.state || undefined, ioWait),
      blockedFunction: it.blockedFunction || undefined,
      thread: await getThreadInfo(engine, asUtid(it.utid)),
      wakerThreadInfo: wakerThreadInfo,
    });
  }
  return result;
}

export async function getThreadState(
    engine: EngineProxy, id: number): Promise<ThreadState|undefined> {
  const result = await getThreadStateFromConstraints(engine, {
    filters: [`id=${id}`],
  });
  if (result.length > 1) {
    throw new Error(`thread_state table has more than one row with id ${id}`);
  }
  if (result.length === 0) {
    return undefined;
  }
  return result[0];
}

export function goToSchedSlice(cpu: number, id: SchedSqlId, ts: TPTimestamp) {
  let trackId: string|undefined;
  for (const track of Object.values(globals.state.tracks)) {
    if (track.kind === 'CpuSliceTrack' &&
        (track.config as {cpu: number}).cpu === cpu) {
      trackId = track.id;
    }
  }
  if (trackId === undefined) {
    return;
  }
  globals.makeSelection(Actions.selectSlice({id, trackId}));
  // TODO(stevegolton): scrollToTrackAndTs() should take a TPTimestamp
  scrollToTrackAndTs(trackId, Number(ts));
}

export function goToThreadStateSlice(
    id?: ThreadStateSqlId, utid?: Utid, ts?: TPTimestamp) {
  if (id === undefined || utid === undefined || ts === undefined) {
    return;
  }

  // TODO(Liangliang Sui): Same logic as goToSchedSlice extract.
  let trackId: string|number|undefined;
  for (const track of Object.values(globals.state.tracks)) {
    if (track.kind === 'ThreadStateTrack' &&
        (track.config as {utid: number}).utid === utid) {
      trackId = track.id;
    }
  }

  if (trackId && id) {
    globals.makeSelection(Actions.selectThreadState({
      id,
      trackId: trackId.toString(),
    }));

    scrollToTrackAndTs(trackId, Number(ts), true);
  }
}

function stateToValue(
    state: string,
    cpu: number|undefined,
    id: SchedSqlId|undefined,
    ts: TPTimestamp): Value|null {
  if (!state) {
    return null;
  }
  if (id === undefined || cpu === undefined) {
    return value(state);
  }
  return value(`${state} on CPU ${cpu}`, {
    rightButton: {
      action: () => {
        goToSchedSlice(cpu, id, ts);
      },
      hoverText: 'Go to CPU slice',
    },
  });
}

export function threadStateToDict(state: ThreadState): Dict {
  const result: {[name: string]: Value|null} = {};

  result['Start time'] = value(timeToCode(toTraceTime(state.ts)));
  result['Duration'] = value(timeToCode(fromNs(state.dur)));
  result['State'] =
      stateToValue(state.state, state.cpu, state.schedSqlId, state.ts);
  result['Blocked function'] = maybeValue(state.blockedFunction);
  const process = state?.thread?.process;
  result['Process'] = maybeValue(process ? getProcessName(process) : undefined);
  const thread = state?.thread;
  result['Thread'] = maybeValue(thread ? getThreadName(thread) : undefined);
  const wakeThreadStateInfo = state.wakerThreadInfo;
  if (wakeThreadStateInfo) {
    const process = wakeThreadStateInfo.wakerThread.process;
    result['Waker'] = dict({
      'Process': maybeValue(process ? getProcessName(process) : undefined),
      'Thread': maybeValue(`${wakeThreadStateInfo.wakerThread.name}
                                [${wakeThreadStateInfo.wakerThread.tid}]`, {
        rightButton: {
          action: () => {
            goToThreadStateSlice(wakeThreadStateInfo.wakerThreadStateSqlId,
                  wakeThreadStateInfo.wakerThread.utid,
                  wakeThreadStateInfo.wakerThreadStateTs)
          },
          hoverText: 'Go to Thread State Slice',
        },
      })
    });
  }
  result['SQL id'] = value(`thread_state[${state.threadStateSqlId}]`, {
    contextMenu: [
      menuItem(
          'Copy SQL query',
          () => {
            copyToClipboard(`select * from thread_state where id=${
                state.threadStateSqlId}`);
          }),
    ],
  });

  return dict(result);
}
