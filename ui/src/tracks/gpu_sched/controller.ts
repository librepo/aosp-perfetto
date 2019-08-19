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
  //SliceData,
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
      await this.query(`create view ${this.tableName('gpuSched')} as
          select ts, dur, name, ctxId, jobId, submissionId, priority, hwqueueId, msg
          from (
            select arg_set_id, ts, dur, name
            from internal_slice
            where ref_type = 'gpu'
            and ts >= ${startNs}
            and ts <= ${endNs}
          ) as slicetable
          left join (
            select arg_set_id, int_value as ctxId
            from args where key = 'ctx_id'
          ) as ctx_id_t on slicetable.arg_set_id = ctx_id_t.arg_set_id
          left join (
            select arg_set_id, int_value as jobId
            from args where key = 'job_id'
          ) as job_id_t on slicetable.arg_set_id = job_id_t.arg_set_id
          left join (
            select arg_set_id, int_value as submissionId
            from args where key = 'submission_id'
          ) as submission_id_t on slicetable.arg_set_id = submission_id_t.arg_set_id
          left join (
            select arg_set_id, int_value as priority
            from args where key = 'priority'
          ) as priority_t on slicetable.arg_set_id = priority_t.arg_set_id
          left join (
            select arg_set_id, int_value as hwqueueId
            from args where key = 'hwqueue_id'
          ) as hwqueue_id_t on slicetable.arg_set_id = hwqueue_id_t.arg_set_id
          left join (
            select arg_set_id, string_value as msg
            from args where key = 'msg'
          ) as msg_t on slicetable.arg_set_id = msg_t.arg_set_id;`);
      await this.query(
          `create virtual table ${this.tableName('span')} using span_join(${
              this.tableName('gpuSched')} PARTITIONED ctxId, ${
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
      window_start=${windowStartNs},
      window_dur=${windowDurNs},
      quantum=${isQuantized ? bucketSizeNs : 0}
      where rowid = 0;`);

    if (isQuantized) {
      return this.computeSummary(
          fromNs(windowStartNs), end, resolution, bucketSizeNs);
    } else {
      // return this.computeSlices(fromNs(windowStartNs), end, resolution);
      return this.computeSummary(
          fromNs(windowStartNs), end, resolution, bucketSizeNs);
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
        where ctxId = ${this.config.ctxId}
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

  // private async computeSlices(start: number, end: number, resolution:
  // number): Promise<SliceData> {
  //}

  onDestroy(): void {
    if (this.setup) {
      this.query(`drop table ${this.tableName('window')}`);
      this.query(`drop table ${this.tableName('span')}`);
      this.setup = false;
    }
  }
}

trackControllerRegistry.register(GpuSchedTrackController);
