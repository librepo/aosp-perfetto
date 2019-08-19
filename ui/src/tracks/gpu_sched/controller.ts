/*
 * Copyright 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

import {fromNs, toNs} from '../../common/time';
import {LIMIT} from '../../common/track_data';

import {
  TrackController,
  trackControllerRegistry
} from '../../controller/track_controller';

import {
  Config,
  Data,
  GPU_SCHED_TRACK_KIND,
  SliceData,
  SummaryData
} from './common';

class GpuSchedTrackController extends TrackController<Config, Data> {
  static readonly kind = GPU_SCHED_TRACK_KIND;
  private setup = false;

  async onBoundsChange(start: number, end: number, resolution: number):
      Promise<Data> {
    const startNs = toNs(start);
    const endNs = toNs(end);

    if (this.setup === false) {
      await this.query(
          `create virtual table ${this.tableName('window')} using window;`);

      await this.query(`create view ${this.tableName('gpu_sched')} as
          select slice_id, ts, dur, name, ctx_id, job_id, submission_id,
            priority, hwqueue_id, msg
          from (
            select arg_set_id, slice_id, ts, dur, name
            from internal_slice
            where ref_type = 'gpu' and ts >= ${startNs} and ts <= ${endNs}
          ) as t0
          left join (
            select arg_set_id, int_value as ctx_id
            from args where key = 'ctx_id'
          ) as t1 on t0.arg_set_id = t1.arg_set_id
          left join (
            select arg_set_id, int_value as job_id
            from args where key = 'job_id'
          ) as t2 on t0.arg_set_id = t2.arg_set_id
          left join (
            select arg_set_id, int_value as submission_id
            from args where key = 'submission_id'
          ) as t3 on t0.arg_set_id = t3.arg_set_id
          left join (
            select arg_set_id, int_value as priority
            from args where key = 'priority'
          ) as t4 on t0.arg_set_id = t4.arg_set_id
          left join (
            select arg_set_id, int_value as hwqueue_id
            from args where key = 'hwqueue_id'
          ) as t5 on t0.arg_set_id = t5.arg_set_id
          left join (
            select arg_set_id, string_value as msg
            from args where key = 'msg'
          ) as t6 on t0.arg_set_id = t6.arg_set_id;`);

      await this.query(
          `create virtual table ${this.tableName('span')} using span_join(${
              this.tableName('gpu_sched')} PARTITIONED ctx_id, ${
              this.tableName('window')});`);

      this.setup = true;
    }

    const isQuantized = this.shouldSummarize(resolution);
    // |resolution| is in s/px we want # ns for 10px window:
    const bucketSizeNs = Math.round(resolution * 10 * 1e9);
    let windowStartNs = startNs;
    if (isQuantized) {
      windowStartNs = Math.floor(windowStartNs / bucketSizeNs) * bucketSizeNs;
    }
    const windowDurNs = Math.max(1, endNs - windowStartNs);

    this.query(`update ${this.tableName('window')} set
        window_start = ${windowStartNs},
        window_dur = ${windowDurNs},
        quantum = ${isQuantized ? bucketSizeNs : 0}
        where rowid = 0;`);

    if (isQuantized) {
      return this.computeSummary(
          fromNs(windowStartNs), end, resolution, bucketSizeNs);
    } else {
      return this.computeSlices(fromNs(windowStartNs), end, resolution);
    }
  }

  private async computeSummary(
      start: number, end: number, resolution: number,
      bucketSizeNs: number): Promise<SummaryData> {
    const startNs = toNs(start);
    const endNs = toNs(end);
    const numBuckets = Math.ceil((endNs - startNs) / bucketSizeNs);
    const rawResult = await this.query(`
        select
          quantum_ts as bucket,
          sum(1000000)/cast(${bucketSizeNs} as float) as utilization
        from ${this.tableName('span')}
        where ctx_id = ${this.config.ctxId}
        group by quantum_ts limit ${LIMIT}`);
    const numRows = +rawResult.numRecords;

    const summary: Data = {
      kind: 'summary',
      start,
      end,
      resolution,
      length: numRows,
      bucketSizeSeconds: fromNs(bucketSizeNs),
      utilizations: new Float64Array(numBuckets),
    };
    const cols = rawResult.columns;
    for (let row = 0; row < numRows; row++) {
      const bucket = +cols[0].longValues![row];
      summary.utilizations[bucket] = +cols[1].doubleValues![row];
    }
    return summary;
  }

  private async computeSlices(start: number, end: number, resolution: number):
      Promise<SliceData> {
    const rawResult = await this.query(`
        select ts, name, job_id, submission_id, priority, hwqueue_id, msg, slice_id
        from ${this.tableName('span')}
        where ctx_id = ${this.config.ctxId};`);

    const numRows = +rawResult.numRecords;
    const slices: SliceData = {
      kind: 'slice',
      start,
      end,
      resolution,
      length: numRows,
      starts: new Float64Array(numRows),
      ends: new Float64Array(numRows),
      name: new Array<string>(numRows),
      jobId: new Uint32Array(numRows),
      submissionId: new Uint32Array(numRows),
      priority: new Uint32Array(numRows),
      hwqueueId: new Uint32Array(numRows),
      msg: new Array<string>(numRows),
      sliceId: new Uint32Array(numRows),
    };

    const cols = rawResult.columns;
    for (let row = 0; row < numRows; row++) {
      slices.starts[row] = fromNs(+cols[0].longValues![row]);
      slices.ends[row] = slices.starts[row] + 1e-5;
      slices.name[row] = cols[1].stringValues![row];
      slices.jobId[row] = +cols[2].longValues![row];
      slices.submissionId[row] = +cols[3].longValues![row];
      slices.priority[row] = +cols[4].longValues![row];
      slices.hwqueueId[row] = +cols[5].longValues![row];
      slices.msg[row] = cols[6].stringValues![row];
      slices.sliceId[row] = +cols[7].longValues![row];
    }

    return slices;
  }

  onDestroy(): void {
    if (this.setup) {
      this.query(`drop table ${this.tableName('window')}`);
      this.query(`drop table ${this.tableName('span')}`);
      this.setup = false;
    }
  }
}

trackControllerRegistry.register(GpuSchedTrackController);
