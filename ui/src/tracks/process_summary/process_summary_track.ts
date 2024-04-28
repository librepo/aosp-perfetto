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

import {BigintMath as BIMath} from '../../base/bigint_math';
import {assertExists, assertTrue} from '../../base/logging';
import {duration, Time, time} from '../../base/time';
import {colorForThread} from '../../core/colorizer';
import {TrackData} from '../../common/track_data';
import {EngineProxy, TimelineFetcher} from '../../common/track_helper';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {globals} from '../../frontend/globals';
import {PanelSize} from '../../frontend/panel';
import {Track} from '../../public';
import {LONG, NUM, QueryResult} from '../../trace_processor/query_result';

export const PROCESS_SUMMARY_TRACK = 'ProcessSummaryTrack';

interface Data extends TrackData {
  starts: BigInt64Array;
  ends: BigInt64Array;
  trackDepths: Uint32Array;
  utids: Uint32Array;
}

export interface Config {
  pidForColor: number;
  upid: number | null;
  utid: number | null;
}

const MARGIN_TOP = 5;
const RECT_HEIGHT = 30;
const TRACK_HEIGHT = MARGIN_TOP * 2 + RECT_HEIGHT;
const TRACK_LIMIT = 8;

export class ProcessSummaryTrack implements Track {
  private fetcher = new TimelineFetcher<Data>(this.onBoundsChange.bind(this));
  private engine: EngineProxy;
  private config: Config;
  private trackKey: string;

  constructor(engine: EngineProxy, config: Config, trackKey: string) {
    this.engine = engine;
    this.config = config;
    this.trackKey = trackKey.split('-').join('_');
  }

  async onCreate(): Promise<void> {
    let trackIdQuery: string;
    if (this.config.upid !== null) {
      trackIdQuery = `
        select thread_track.id as track_id
        from thread
        join thread_track using (utid)
        join _thread_available_info_summary using (utid)
        where thread.upid = ${this.config.upid}
        order by slice_count desc
        limit ${TRACK_LIMIT}
      `;
    } else {
      trackIdQuery = `
        select thread_track.id as track_id
        from thread_track
        join _thread_available_info_summary using (utid)
        where utid = ${assertExists(this.config.utid)}
        order by slice_count desc
      `;
    }
    await this.engine.query(`
      create virtual table process_summary_${this.trackKey}
      using __intrinsic_slice_mipmap((
        with _raw_tracks as materialized (
          ${trackIdQuery}
        ),
        _tracks as materialized (
          select track_id, row_number() over () as track_depth
          from _raw_tracks
        )
        select
          id,
          ts,
          iif(
            dur = -1,
            lead(ts, 1, trace_end()) over (partition by track_id order by ts) - ts,
            dur
          ) as dur,
          track_depth as depth
        from slice
        join _tracks using (track_id)
        where slice.depth = 0
        order by ts
      ));
    `);
  }

  async onUpdate(): Promise<void> {
    this.fetcher.requestDataForCurrentTime();
  }

  async onBoundsChange(
    start: time,
    end: time,
    resolution: duration,
  ): Promise<Data> {
    // Resolution must always be a power of 2 for this logic to work
    assertTrue(BIMath.popcount(resolution) === 1, `${resolution} not pow of 2`);

    const queryRes = await this.queryData(start, end, resolution);
    const numRows = queryRes.numRows();
    const slices: Data = {
      start,
      end,
      resolution,
      length: numRows,
      starts: new BigInt64Array(numRows),
      ends: new BigInt64Array(numRows),
      trackDepths: new Uint32Array(numRows),
      utids: new Uint32Array(numRows),
    };

    const it = queryRes.iter({
      ts: LONG,
      dur: LONG,
      trackDepth: NUM,
      utid: NUM,
    });

    for (let row = 0; it.valid(); it.next(), row++) {
      const ts = it.ts;

      slices.starts[row] = ts;
      slices.ends[row] = ts + it.dur;
      slices.trackDepths[row] = it.trackDepth;
      slices.utids[row] = it.utid;
    }
    return slices;
  }

  async onDestroy(): Promise<void> {
    if (this.engine.isAlive) {
      await this.engine.query(
        `drop table if exists process_summary_${this.trackKey};`,
      );
    }
    this.fetcher.dispose();
  }

  getHeight(): number {
    return TRACK_HEIGHT;
  }

  render(ctx: CanvasRenderingContext2D, size: PanelSize): void {
    // TODO: fonts and colors should come from the CSS and not hardcoded here.
    const {visibleTimeScale, visibleTimeSpan} = globals.timeline;
    const data = this.fetcher.data;

    if (data === undefined) return; // Can't possibly draw anything.

    // If the cached trace slices don't fully cover the visible time range,
    // show a gray rectangle with a "Loading..." label.
    checkerboardExcept(
      ctx,
      this.getHeight(),
      0,
      size.width,
      visibleTimeScale.timeToPx(data.start),
      visibleTimeScale.timeToPx(data.end),
    );

    assertTrue(data.starts.length === data.ends.length);
    assertTrue(data.starts.length === data.trackDepths.length);

    const innerTrackHeight = Math.floor(RECT_HEIGHT / TRACK_LIMIT);

    for (let i = 0; i < data.ends.length; i++) {
      const tStart = Time.fromRaw(data.starts[i]);
      const tEnd = Time.fromRaw(data.ends[i]);

      // Cull slices that lie completely outside the visible window
      if (!visibleTimeSpan.intersects(tStart, tEnd)) continue;

      const trackDepth = data.trackDepths[i];
      const utid = data.utids[i];
      const rectStart = visibleTimeScale.timeToPx(tStart);
      const rectEnd = visibleTimeScale.timeToPx(tEnd);
      const rectWidth = Math.max(1, rectEnd - rectStart);

      const threadInfo = globals.threads.get(utid);

      const colorScheme = colorForThread(threadInfo);
      const color = colorScheme.base;
      ctx.fillStyle = color.cssString;
      const y = MARGIN_TOP + innerTrackHeight * trackDepth + trackDepth;
      ctx.fillRect(rectStart, y, rectWidth, innerTrackHeight);
    }
  }

  private async queryData(
    start: time,
    end: time,
    bucketSize: duration,
  ): Promise<QueryResult> {
    return this.engine.query(`
      select
        (z.ts / ${bucketSize}) * ${bucketSize} as ts,
        max(z.dur, ${bucketSize}) as dur,
        z.depth as trackDepth,
        thread_track.utid as utid
      from process_summary_${this.trackKey}(
        ${start}, ${end}, ${bucketSize}
      ) z
      cross join slice using (id)
      cross join thread_track on thread_track.id = slice.track_id
    `);
  }
}
