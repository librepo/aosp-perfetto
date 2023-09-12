// Copyright (C) 2021 The Android Open Source Project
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

import {v4 as uuidv4} from 'uuid';

import {BigintMath as BIMath} from '../../base/bigint_math';
import {searchEq, searchRange} from '../../base/binary_search';
import {assertTrue} from '../../base/logging';
import {SliceMatrix} from '../../base/renderer';
import {duration, time, Time} from '../../base/time';
import {Actions} from '../../common/actions';
import {BasicAsyncTrack} from '../../common/basic_async_track';
import {calcCachedBucketSize} from '../../common/cache_utils';
import {Color, colorForThread} from '../../common/colorizer';
import {
  LONG,
  NUM,
  NUM_NULL,
  QueryResult,
  STR,
  STR_NULL,
} from '../../common/query_result';
import {TrackData} from '../../common/track_data';
import {globals} from '../../frontend/globals';
import {
  EngineProxy,
  Plugin,
  PluginContext,
  PluginInfo,
  TracePluginContext,
  TrackRenderContext,
} from '../../public';

export const PROCESS_SCHEDULING_TRACK_KIND = 'ProcessSchedulingTrack';

// HSL to RGB 0.0-1.0
function hslToRgb(h: number, s: number, l: number) {
  function hue2rgb(p: number, q: number, t: number) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1 / 6) return p + (q - p) * 6 * t;
    if (t < 1 / 2) return q;
    if (t < 2 / 3) return p + (q - p) * (2 / 3 - t) * 6;
    return p;
  }

  if (s === 0) {
    return [l, l, l];  // achromatic
  } else {
    const q = l < 0.5 ? l * (1 + s) : l + s - l * s;
    const p = 2 * l - q;
    const r = hue2rgb(p, q, h + 1 / 3);
    const g = hue2rgb(p, q, h);
    const b = hue2rgb(p, q, h - 1 / 3);
    return [r * 256, g * 256, b * 256];
  }
}

export interface Data extends TrackData {
  kind: 'slice';
  maxCpu: number;

  // Slices are stored in a columnar fashion. All fields have the same length.
  starts: BigInt64Array;
  ends: BigInt64Array;
  utids: Uint32Array;
  cpus: Uint32Array;
  colors: Color[];
}

export interface Config {
  pidForColor: number;
  upid: null|number;
  utid: number;
}

const MARGIN_TOP = 5;
const RECT_HEIGHT = 30;
const TRACK_HEIGHT = MARGIN_TOP * 2 + RECT_HEIGHT;

// This summary is displayed for any processes that have CPU scheduling activity
// associated with them.
class ProcessSchedulingTrack extends BasicAsyncTrack {
  private maxCpu = 0;
  private maxDur = 0n;
  private cachedBucketSize = BIMath.INT64_MAX;
  private data?: Data;
  private startTime?: time;
  private slices?: SliceMatrix;

  constructor(
      private engine: EngineProxy, private trackId: string,
      private upid: number|null) {
    super();
  }

  // Returns a valid SQL table name with the given prefix that should be unique
  // for each track.
  tableName(prefix: string) {
    // Derive table name from, since that is unique for each track.
    // Track ID can be UUID but '-' is not valid for sql table name.
    const idSuffix = this.trackId.split('-').join('_');
    return `${prefix}_${idSuffix}`;
  }

  async onCreate() {
    await this.createSchedView();

    const cpus = await this.engine.getCpus();

    // A process scheduling track should only exist in a trace that has cpus.
    assertTrue(cpus.length > 0);
    this.maxCpu = Math.max(...cpus) + 1;

    const result = (await this.engine.query(`
      select ifnull(max(dur), 0) as maxDur, count(1) as count
      from ${this.tableName('process_sched')}
    `)).iter({maxDur: LONG, count: NUM});
    assertTrue(result.valid());
    this.maxDur = result.maxDur;

    const rowCount = result.count;
    const bucketSize = calcCachedBucketSize(rowCount);
    if (bucketSize === undefined) {
      return;
    }
    await this.engine.query(`
      create table ${this.tableName('process_sched_cached')} as
      select
        (ts + ${bucketSize / 2n}) / ${bucketSize} * ${bucketSize} as cached_tsq,
        ts,
        max(dur) as dur,
        cpu,
        utid
      from ${this.tableName('process_sched')}
      group by cached_tsq, cpu
      order by cached_tsq, cpu
    `);
    this.cachedBucketSize = bucketSize;
  }

  async onBoundsChange(
      ctx: TrackRenderContext, start: time, end: time,
      resolution: duration): Promise<void> {
    assertTrue(this.upid !== null);

    // Resolution must always be a power of 2 for this logic to work
    assertTrue(BIMath.popcount(resolution) === 1, `${resolution} not pow of 2`);

    const queryRes = await this.queryData(start, end, resolution);
    const numRows = queryRes.numRows();
    const slices: Data = {
      kind: 'slice',
      start,
      end,
      resolution,
      length: numRows,
      maxCpu: this.maxCpu,
      starts: new BigInt64Array(numRows),
      ends: new BigInt64Array(numRows),
      cpus: new Uint32Array(numRows),
      utids: new Uint32Array(numRows),
      colors: [],
    };

    const it = queryRes.iter({
      tsq: LONG,
      ts: LONG,
      dur: LONG,
      cpu: NUM,
      utid: NUM,
    });

    const cpuTrackHeight = Math.floor(RECT_HEIGHT / this.maxCpu);

    if (!this.slices) {
      this.slices = new SliceMatrix();
    }

    const offsets = new Float32Array(numRows * 2);
    const scales = new Float32Array(numRows * 2);
    const colors = new Uint8Array(numRows * 3);
    const utids = new Float32Array(numRows);
    const pids = new Float32Array(numRows);

    for (let row = 0; it.valid(); it.next(), row++) {
      const startQ = Time.fromRaw(it.tsq);
      const dur = it.dur;
      const end = Time.add(start, dur);
      const minEnd = Time.add(startQ, resolution);
      const endQ = Time.max(Time.quant(end, resolution), minEnd);
      const cpu = it.cpu;
      const utid = it.utid;

      const relStart = Number(Time.sub(startQ, start));
      const relEnd = Number(Time.sub(endQ, start));

      const y = cpuTrackHeight * cpu + cpu;

      offsets[row * 2 + 0] = relStart;
      offsets[row * 2 + 1] = y;

      scales[row * 2 + 0] = relEnd - relStart;
      scales[row * 2 + 1] = cpuTrackHeight;

      utids[row] = utid;
      pids[row] = 65535;

      const threadInfo = globals.threads.get(utid);
      const color = colorForThread(threadInfo);
      slices.colors.push(color);
      const h = color.h;
      const s = Math.max(color.s - 20, 0);
      const l = Math.min(color.l + 10, 60);
      const rgb = hslToRgb(h / 360, s / 100, l / 100);
      colors.set(rgb, row * 3);

      slices.starts[row] = startQ;
      slices.ends[row] = endQ;
      slices.cpus[row] = it.cpu;
      slices.utids[row] = it.utid;
      slices.end = Time.max(endQ, slices.end);
    }

    this.slices.colors = colors;
    this.slices.offsets = offsets;
    this.slices.scales = scales;
    this.slices.utids = utids;
    this.slices.pids = pids;
    this.slices.dirtyBuffers = true;
    this.slices.position.y = MARGIN_TOP;

    if (ctx.scene) {
      ctx.scene.clear();
      ctx.scene.addChild(this.slices);
    }

    this.data = slices;
    this.startTime = start;
  }

  private queryData(start: time, end: time, bucketSize: duration):
      Promise<QueryResult> {
    const isCached = this.cachedBucketSize <= bucketSize;
    const tsq = isCached ?
        `cached_tsq / ${bucketSize} * ${bucketSize}` :
        `(ts + ${bucketSize / 2n}) / ${bucketSize} * ${bucketSize}`;
    const queryTable = isCached ? this.tableName('process_sched_cached') :
                                  this.tableName('process_sched');
    const constraintColumn = isCached ? 'cached_tsq' : 'ts';

    // The mouse move handler depends on slices being sorted by cpu then tsq
    return this.engine.query(`
      select
        ${tsq} as tsq,
        ts,
        max(dur) as dur,
        cpu,
        utid
      from ${queryTable}
      where
        ${constraintColumn} >= ${start - this.maxDur} and
        ${constraintColumn} <= ${end}
      group by tsq, cpu
      order by cpu, tsq
    `);
  }

  private async createSchedView() {
    await this.engine.query(`
      create view ${this.tableName('process_sched')} as
      select ts, dur, cpu, utid
      from experimental_sched_upid
      where
        utid != 0 and
        upid = ${this.upid}
    `);
  }

  // private mousePos?: {x: number, y: number};
  // private utidHoveredInThisTrack = -1;

  getHeight(): number {
    return TRACK_HEIGHT;
  }

  renderCanvas(ctx: TrackRenderContext): void {
    const {
      visibleTimeScale,
    } = globals.frontendLocalState;

    if (this.startTime === undefined) return;
    const {scene} = ctx;
    if (!scene) return;
    if (!this.slices) return;
    if (!this.data) return;

    const pxPerNano = 1 / visibleTimeScale.nanosPerPx;

    const windowStart = visibleTimeScale.timeSpan.start;
    const relativeWindowStart = windowStart.subTime(this.startTime);
    const timeOffset = -relativeWindowStart.nanos;
    const offsetPx = timeOffset * pxPerNano;

    this.slices.position.x = offsetPx;
    this.slices.scale.x = pxPerNano;

    // // Update the colors according to the highlighted slice...
    // for (let i = 0; i < this.data.ends.length; i++) {
    //   // for (let i = 0; i < this.slices.colors.length; i += 3) {
    //   const utid = this.data.utids[i];
    //   const threadInfo = globals.threads.get(utid);
    //   const pid = (threadInfo ? threadInfo.pid : -1) || -1;
    //   const isHovering = globals.state.hoveredUtid !== -1;
    //   const isThreadHovered = globals.state.hoveredUtid === utid;
    //   const isProcessHovered = globals.state.hoveredPid === pid;
    //   const color = {...this.data.colors[i]};
    //   if (isHovering && !isThreadHovered) {
    //     if (!isProcessHovered) {
    //       color.l = 90;
    //       color.s = 0;
    //     } else {
    //       color.l = Math.min(color.l + 30, 80);
    //       color.s -= 20;
    //     }
    //   } else {
    //     color.l = Math.min(color.l + 10, 60);
    //     color.s -= 20;
    //   }
    //   const col = hslToRgb(color.h / 360, color.s / 100, color.l / 100);
    //   this.slices.colors.set(col, i * 3);
    // }

    // this.slices.dirtyBuffers = true;

    this.slices.hoveredUtid = globals.state.hoveredUtid;
    this.slices.hoveredPid = globals.state.hoveredPid;
  }

  onMouseMove(pos: {x: number, y: number}) {
    const data = this.data;
    // this.mousePos = pos;
    if (data === undefined) return;
    if (pos.y < MARGIN_TOP || pos.y > MARGIN_TOP + RECT_HEIGHT) {
      // this.utidHoveredInThisTrack = -1;
      globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
      return;
    }

    const cpuTrackHeight = Math.floor(RECT_HEIGHT / data.maxCpu);
    const cpu = Math.floor((pos.y - MARGIN_TOP) / (cpuTrackHeight + 1));
    const {visibleTimeScale} = globals.frontendLocalState;
    const t = visibleTimeScale.pxToHpTime(pos.x).toTime('floor');

    const [i, j] = searchRange(data.starts, t, searchEq(data.cpus, cpu));
    if (i === j || i >= data.starts.length || t > data.ends[i]) {
      // this.utidHoveredInThisTrack = -1;
      globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
      return;
    }

    const utid = data.utids[i];
    // this.utidHoveredInThisTrack = utid;
    const threadInfo = globals.threads.get(utid);
    const pid = threadInfo ? (threadInfo.pid ? threadInfo.pid : -1) : -1;
    globals.dispatch(Actions.setHoveredUtidAndPid({utid, pid}));
  }

  onMouseOut() {
    // this.utidHoveredInThisTrack = -1;
    globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
    // this.mousePos = undefined;
  }
}

class ProcessSchedulingPlugin implements Plugin {
  private upidToUuid = new Map<number, string>();
  private utidToUuid = new Map<number, string>();

  onActivate(_ctx: PluginContext): void {
    //
  }

  async onTraceLoad(ctx: TracePluginContext): Promise<void> {
    // Add various tracks
    await this.addProcessTrackGroups(ctx);
  }

  async addProcessTrackGroups(ctx: TracePluginContext): Promise<void> {
    // We want to create groups of tracks in a specific order.
    // The tracks should be grouped:
    //    by upid
    //    or (if upid is null) by utid
    // the groups should be sorted by:
    //  Chrome-based process rank based on process names (e.g. Browser)
    //  has a heap profile or not
    //  total cpu time *for the whole parent process*
    //  process name
    //  upid
    //  thread name
    //  utid
    const result = await ctx.engine.query(`
    select
      the_tracks.upid,
      the_tracks.utid,
      total_dur as hasSched,
      hasHeapProfiles,
      process.pid as pid,
      thread.tid as tid,
      process.name as processName,
      thread.name as threadName,
      package_list.debuggable as isDebuggable,
      ifnull((
        select group_concat(string_value)
        from args
        where
          process.arg_set_id is not null and
          arg_set_id = process.arg_set_id and
          flat_key = 'chrome.process_label'
      ), '') AS chromeProcessLabels,
      (case process.name
         when 'Browser' then 3
         when 'Gpu' then 2
         when 'Renderer' then 1
         else 0
      end) as chromeProcessRank
    from (
      select upid, 0 as utid from process_track
      union
      select upid, 0 as utid from process_counter_track
      union
      select upid, utid from thread_counter_track join thread using(utid)
      union
      select upid, utid from thread_track join thread using(utid)
      union
      select upid, utid from sched join thread using(utid) group by utid
      union
      select upid, 0 as utid from (
        select distinct upid
        from perf_sample join thread using (utid) join process using (upid)
        where callsite_id is not null)
      union
      select upid, utid from (
        select distinct(utid) from cpu_profile_stack_sample
      ) join thread using(utid)
      union
      select distinct(upid) as upid, 0 as utid from heap_profile_allocation
      union
      select distinct(upid) as upid, 0 as utid from heap_graph_object
    ) the_tracks
    left join (
      select upid, sum(thread_total_dur) as total_dur
      from (
        select utid, sum(dur) as thread_total_dur
        from sched where dur != -1 and utid != 0
        group by utid
      )
      join thread using (utid)
      group by upid
    ) using(upid)
    left join (
      select
        distinct(upid) as upid,
        true as hasHeapProfiles
      from heap_profile_allocation
      union
      select
        distinct(upid) as upid,
        true as hasHeapProfiles
      from heap_graph_object
    ) using (upid)
    left join (
      select
        thread.upid as upid,
        sum(cnt) as perfSampleCount
      from (
          select utid, count(*) as cnt
          from perf_sample where callsite_id is not null
          group by utid
      ) join thread using (utid)
      group by thread.upid
    ) using (upid)
    left join (
      select
        process.upid as upid,
        sum(cnt) as sliceCount
      from (select track_id, count(*) as cnt from slice group by track_id)
        left join thread_track on track_id = thread_track.id
        left join thread on thread_track.utid = thread.utid
        left join process_track on track_id = process_track.id
        join process on process.upid = thread.upid
          or process_track.upid = process.upid
      where process.upid is not null
      group by process.upid
    ) using (upid)
    left join thread using(utid)
    left join process using(upid)
    left join package_list using(uid)
    order by
      chromeProcessRank desc,
      hasHeapProfiles desc,
      perfSampleCount desc,
      total_dur desc,
      sliceCount desc,
      processName asc nulls last,
      the_tracks.upid asc nulls last,
      threadName asc nulls last,
      the_tracks.utid asc nulls last;
  `);

    const it = result.iter({
      utid: NUM,
      upid: NUM_NULL,
      tid: NUM_NULL,
      pid: NUM_NULL,
      threadName: STR_NULL,
      processName: STR_NULL,
      hasSched: NUM_NULL,
      hasHeapProfiles: NUM_NULL,
      isDebuggable: NUM_NULL,
      chromeProcessLabels: STR,
    });
    for (; it.valid(); it.next()) {
      const utid = it.utid;
      const tid = it.tid;
      const upid = it.upid;
      const pid = it.pid;
      const hasSched = !!it.hasSched;

      // Group by upid if present else by utid.
      let pUuid =
          upid === null ? this.utidToUuid.get(utid) : this.upidToUuid.get(upid);
      // These should only happen once for each track group.
      if (pUuid === undefined) {
        pUuid = this.getOrCreateUuid(utid, upid);

        if (hasSched) {
          ctx.addTrack({
            uri: `/proc/${utid}/summary`,
            displayName: `${upid === null ? tid : pid} summary`,
            trackFactory: ({trackInstanceId}) => {
              return new ProcessSchedulingTrack(
                  ctx.engine, trackInstanceId, upid);
            },
          });
        }
      }
    }
  }

  private getOrCreateUuid(utid: number, upid: number|null) {
    let uuid = this.getUuidUnchecked(utid, upid);
    if (uuid === undefined) {
      uuid = uuidv4();
      if (upid === null) {
        this.utidToUuid.set(utid, uuid);
      } else {
        this.upidToUuid.set(upid, uuid);
      }
    }
    return uuid;
  }

  getUuidUnchecked(utid: number, upid: number|null) {
    return upid === null ? this.utidToUuid.get(utid) :
                           this.upidToUuid.get(upid);
  }
}

export const plugin: PluginInfo = {
  pluginId: 'perfetto.ProcessScheduling',
  plugin: ProcessSchedulingPlugin,
};
