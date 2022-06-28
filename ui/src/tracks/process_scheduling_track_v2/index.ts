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

// This is used to generate previews for the compressed track groups.
// cpu_slices.ts is the one that shows the CPU scheduling slices at the
// top of the trace.

import {Actions} from '../../common/actions';
import {colorForThread, GRAY_COLOR} from '../../common/colorizer';
import {NUM, NUM_NULL} from '../../common/query_result';
import {
  BASE_SLICE_ROW,
  BaseSliceTrack,
  BaseSliceTrackTypes,
  OnSliceClickArgs,
  OnSliceOverArgs,
} from '../../frontend/base_slice_track';
import {globals} from '../../frontend/globals';
import {Slice} from '../../frontend/slice';
import {SLICE_LAYOUT_FIXED_DEFAULTS} from '../../frontend/slice_layout';
import {NewTrackArgs} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

interface ProcSchedSlice extends Slice {
  utid: number;
}

interface Config {
  pidForColor: number;
  upid: null|number;
  utid: number;
}

const PROC_SCHED_SLICE_ROW = {
  // Base columns (tsq, ts, dur, id, depth)
  ...BASE_SLICE_ROW,

  // Impl-specific columns.
  utid: NUM,
};
type ProcSchedSliceRow = typeof PROC_SCHED_SLICE_ROW;

interface ProcSchedTrackTypes extends BaseSliceTrackTypes {
  row: ProcSchedSliceRow;
  slice: ProcSchedSlice;
  config: Config;
}

export class ProcessSchedulingOverviewTrack extends
    BaseSliceTrack<ProcSchedTrackTypes> {
  static readonly kind: string = 'ProcessSchedulingOverviewTrackV2';
  static create(args: NewTrackArgs) {
    return new ProcessSchedulingOverviewTrack(args);
  }

  private pid = -1;
  private color = GRAY_COLOR;
  constructor(args: NewTrackArgs) {
    super(args);
    this.selectionKinds = ['SLICE'];
  }

  getRowSpec() {
    return PROC_SCHED_SLICE_ROW;
  }

  rowToSlice(row: ProcSchedSliceRow): ProcSchedSlice {
    const slice: Slice = super.rowToSlice(row);
    slice.color = slice.baseColor = this.color;
    return {...slice, utid: row.utid};
  }

  prepareSlices(slices: ProcSchedSlice[]) {
    for (const slice of slices) {
      // TODO(hjd): Move to ColorizerV2
      const isHovering = globals.state.hoveredUtid !== -1;
      const isThreadHovered = globals.state.hoveredUtid === slice.utid;
      const isProcessHovered = globals.state.hoveredPid === this.pid;
      const baseColor = slice.baseColor;
      slice.color = {
        c: 'TODO(hjd): remove color name',
        h: baseColor.h,
        s: baseColor.s,
        l: baseColor.l,
      };
      if (isHovering && !isThreadHovered) {
        if (!isProcessHovered) {
          slice.color.l = 90;
          slice.color.s = 0;
        } else {
          slice.color.l = Math.min(baseColor.l + 30, 80);
          slice.color.s -= 20;
        }
      } else {
        slice.color.l = Math.min(baseColor.l + 10, 60);
        slice.color.s -= 20;
      }
    }
  }

  async initSqlTable(tableName: string): Promise<void> {
    const cpus = await this.engine.getCpus();
    const numCpus = Math.max(...cpus) + 1;
    this.setSliceLayout({
      ...SLICE_LAYOUT_FIXED_DEFAULTS,
      fixedHeight: 40,
      padding: 3,
      rowSpacing: 1,
      minDepth: numCpus,
      maxDepth: numCpus,
    });

    let sql = `select pid from process where upid=${this.config.upid}`;
    const res = await this.engine.query(sql);
    const row = res.firstRow({pid: NUM_NULL});
    this.pid = row.pid || -1;
    this.color = colorForThread({tid: this.pid});

    sql = `create view ${tableName} as
    with utids as materialized (
      select utid from thread where upid = ${this.config.upid} and utid != 0
    )
    select
      ts,
      dur,
      id,
      cpu as depth,
      utid
    from sched where utid in utids`;
    await this.engine.query(sql);
  }

  onSliceOver(args: OnSliceOverArgs<ProcSchedSlice>) {
    const slice = args.slice;
    const threadInfo = globals.threads.get(slice.utid);
    const hoveredPid = this.pid;
    globals.dispatch(
        Actions.setHoveredUtidAndPid({utid: slice.utid, pid: hoveredPid}));

    if (threadInfo !== undefined) {
      args.tooltip = [`T: ${threadInfo.threadName} [${threadInfo.tid}]`];
      if (threadInfo.pid !== undefined) {
        args.tooltip.push(
            `P: ${threadInfo.procName || ''} [${threadInfo.pid}]`);
      }
    }
  }

  onSliceOut() {
    globals.dispatch(Actions.setHoveredUtidAndPid({utid: -1, pid: -1}));
  }

  onSliceClick(args: OnSliceClickArgs<ProcSchedSlice>) {
    globals.makeSelection(
        Actions.selectSlice({id: args.slice.id, trackId: this.trackId}));
  }
}

trackRegistry.register(ProcessSchedulingOverviewTrack);
