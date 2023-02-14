import {assertExists} from '../base/logging';
import {Actions} from '../common/actions';
import {EngineProxy} from '../common/engine';
import {NUM, NUM_NULL, STR_NULL} from '../common/query_result';
import {fromNs, timeToCode} from '../common/time';

import {ArgsDict, argsDict, ArgValue, maybeValue, value} from './args';
import {globals} from './globals';
import {scrollToTrackAndTs} from './scroll_helper';
import {SchedSqlId, ThreadStateSqlId, TPTimestamp} from './sql_types';
import {constraintsToString, SQLConstraints} from './sql_utils';
import {
  getProcessName,
  getThreadInfo,
  getThreadName,
  getThreadState,
  getThreadStateFromConstraints,
  ThreadInfo,
  ThreadState,
} from './thread_state';

export interface SchedSliceInfo {
  schedSqlId: SchedSqlId;
  threadStateSqlId?: ThreadStateSqlId;
  ts: TPTimestamp;
  dur: number;
  priority: number;
  endState?: string;
  cpu: number;
  thread: ThreadInfo;
}

export async function getSchedSliceInfo(
    engine: EngineProxy, id: SchedSqlId): Promise<SchedSliceInfo> {
  const result = await getSchedSliceInfoFromConstraints(engine, {
    where: [`id=${id}`],
  });
  return result[0];
}

export type SchedSlice = SchedSliceInfo&{
  wakeupTs?: TPTimestamp,
  waker?: SchedSliceInfo,
  previous?: SchedSliceInfo,
};

export async function getSchedSlice(
    engine: EngineProxy, id: SchedSqlId): Promise<SchedSlice> {
  return await schedSliceInfoToSchedSlice(
      engine, await getSchedSliceInfo(engine, id));
}

export async function schedSliceInfoToSchedSlice(
    engine: EngineProxy, sched: SchedSliceInfo): Promise<SchedSlice> {
  if (!sched.threadStateSqlId) {
    return sched;
  }
  const wakerOrPreviousId =
      await getWakerOrPreviousSlice(engine, sched.threadStateSqlId);
  const getInfo = async (id: SchedSqlId|undefined) => {
    if (!id) {
      return undefined;
    }
    return await getSchedSliceInfo(engine, id);
  };
  return {
    ...sched,
    wakeupTs: wakerOrPreviousId.wakeupTs,
    waker: await getInfo(wakerOrPreviousId.waker),
    previous: await getInfo(wakerOrPreviousId.previous),
  };
}

async function getPreviousThreadState(
    engine: EngineProxy, state: ThreadState): Promise<ThreadState> {
  return (await getThreadStateFromConstraints(engine, {
    where: [
      `utid=${assertExists(state.thread).utid}`,
      `ts < ${state.ts}`,
    ],
    orderBy: [
      'ts',
    ],
    descOrder: true,
    limit: 1,
  }))[0];
}

async function getSchedSliceFromTimestamp(
    engine: EngineProxy, ts: TPTimestamp, utid: number):
    Promise<SchedSliceInfo> {
  const result = await getSchedSliceInfoFromConstraints(engine, {
    where: [`ts < ${ts}`, `ts + dur > ${ts}`, `utid=${utid}`],
    orderBy: ['ts'],
    descOrder: true,
    limit: 1,
  });
  return result[0];
}

// FIXME: wakeupTs and waker should be in the same struct.
async function getWakerOrPreviousSlice(
    engine: EngineProxy, threadStateSqlId: number): Promise<{
  wakeupTs?: TPTimestamp,
  waker?: SchedSqlId,
  previous?: SchedSqlId,
}> {
  let threadState: ThreadState = await getThreadState(engine, threadStateSqlId);
  do {
    threadState = await getPreviousThreadState(engine, threadState);
  } while (threadState.wakerThread === undefined &&
           threadState.schedSqlId === undefined);
  const waker = threadState.wakerThread ?
      (await getSchedSliceFromTimestamp(
           engine, threadState.ts, threadState.wakerThread.utid))
          .schedSqlId :
      undefined;
  return {
    wakeupTs: waker ? threadState.ts : undefined,
    waker,
    previous: waker ? undefined : threadState.schedSqlId,
  };
}

async function getSchedSliceInfoFromConstraints(
    engine: EngineProxy,
    constraints: SQLConstraints): Promise<SchedSliceInfo[]> {
  const it = (await engine.query(`
    SELECT
      sched.id as schedSqlId,
      (
        select thread_state.id
        from thread_state
        where 
          thread_state.ts=sched.ts and
          thread_state.utid=sched.utid and
          thread_state.cpu=sched.cpu
        limit 1
      ) as threadStateSqlId,
      ts,
      dur,
      priority,
      end_state as endState,
      cpu,
      utid
     FROM sched
     ${constraintsToString(constraints)}
  `)).iter({
    schedSqlId: NUM,
    threadStateSqlId: NUM_NULL,
    ts: NUM,
    dur: NUM,
    priority: NUM,
    endState: STR_NULL,
    cpu: NUM,
    utid: NUM,
  });

  const result: SchedSliceInfo[] = [];

  for (; it.valid(); it.next()) {
    result.push({
      schedSqlId: it.schedSqlId as SchedSqlId,
      threadStateSqlId:
          (it.threadStateSqlId as ThreadStateSqlId | null) || undefined,
      ts: it.ts as TPTimestamp,
      dur: it.dur,
      priority: it.priority,
      endState: it.endState || undefined,
      cpu: it.cpu,
      thread: await getThreadInfo(engine, it.utid),
    });
  }
  return result;
}

export function schedSliceInfoToArgs(sched: SchedSliceInfo): ArgsDict {
  const goToThreadState: () => void = () => {
    if (!sched.threadStateSqlId) return;
    let trackId: string|number|undefined;
    for (const track of Object.values(globals.state.tracks)) {
      if (track.kind === 'ThreadStateTrack' &&
          (track.config as {utid: number}).utid === sched.thread.utid) {
        trackId = track.id;
      }
    }
    if (!trackId) return;
    globals.makeSelection(Actions.selectThreadState({
      id: sched.threadStateSqlId,
      trackId: trackId.toString(),
    }));

    scrollToTrackAndTs(trackId, sched.ts, true);
  };

  const args: {[name: string]: ArgValue|null} = {};
  args['Process'] = maybeValue(getProcessName(sched.thread?.process));
  args['Thread'] = maybeValue(getThreadName(sched.thread), {
    rightButton: {
      action: goToThreadState,
      hoverText: 'Go to thread',
    },
  });
  args['Start time'] =
      value(timeToCode(fromNs(sched.ts) - globals.state.traceTime.startSec));
  args['Duration'] = value(timeToCode(fromNs(sched.dur)));
  args['Priority'] = value(`${sched.priority}`);
  args['End State'] = maybeValue(sched.endState);
  args['SQL ref'] = value(`sched[${sched.schedSqlId}]`);
  return argsDict(args);
}
