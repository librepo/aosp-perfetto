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

import {assertTrue} from '../../base/logging';
import {Engine} from '../../common/engine';
import {NUM, NUM_NULL, STR_NULL} from '../../common/query_result';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {globals} from '../../frontend/globals';
import {Slice} from '../base_slice_track';
import { NAMED_SLICE_ROW, SliceTrack } from '../slice_track';
import {TrackFactory, TrackRegistryV2} from '../track_registry';
import {TrackInfo, TrackKindPriority} from '../track_types';

import {
  CHROME_SLICE_TRACK_KIND,
  Config as ChromeSliceTrackConfig,
  SLICE_TRACK_KIND
} from './common';

interface ChromeSlice extends Slice {
}

// Extend the column spec.
const CHROME_SLICE_ROW = {
  ... NAMED_SLICE_ROW
};

type ChromeSliceRow = typeof CHROME_SLICE_ROW;

class ChromeSliceTrack extends SliceTrack<ChromeSlice, ChromeSliceRow> {

  constructor(trackId: string, config: ChromeSliceTrackConfig) {
    super(trackId, /*sqlTrackId=*/ config.trackId); // It's != trackId.
  }

  // buildViewSqlStatement(tableName: string): string {
  //   return `create view ${tableName} as
  //       select ts, dur, id, depth, ifnull(name, '') as name
  //       from slice where track_id = ${this.sqlTrackId}`;
  // }

  // TODO: this I would love to go away. It really only deals with the arrows
  // for sched latency.
  onRenderCanvas(_ctx: CanvasRenderingContext2D, _selectedSlice?: ChromeSlice) {

  }
}

// TODO the rest of this file is WIP.

class ChromeSliceTrackFactory implements TrackFactory {
  static readonly kind: string = CHROME_SLICE_TRACK_KIND;

  constructor(private engine: Engine) {}

  async listAvailableTracks(): Promise<TrackInfo[]> {
    const queryRes = await this.engine.queryV2(`
        select
          thread_track.utid as utid,
          thread_track.id as trackId,
          thread_track.name as trackName,
          thread.tid as tid,
          thread.name as threadName,
          process.upid as upid,
          process.pid as pid
        from thread_track
        left join thread using(utid)
        left join process using(upid)
        group by thread_track.id
    `);
    const it = queryRes.iter({
      utid: NUM,
      trackId: NUM,
      trackName: STR_NULL,
      tid: NUM_NULL,
      threadName: STR_NULL,
      upid: NUM_NULL,
      pid: NUM_NULL,
    });
    // TODO naming.
    const tracks: TrackInfo[] = [];
    for (; it.valid(); it.next()) {
      const trackKindPriority = ChromeSliceTrackFactory.inferTrackKindPriority(
          it.threadName, it.tid, it.pid);
      const config = {trackId: it.trackId, tid: it.tid};
      tracks.push({
        engineId: this.engine.id,
        kind: SLICE_TRACK_KIND,
        trackKindPriority,
        name: `TID TODO ${it.tid}`,
        trackGroup: SCROLLING_TRACK_GROUP,  // TODO here
        config
      });
    }
    return tracks;
  }

  // TODO: think here. if tracks cache the trackInfo, but later it's changed
  // in the state.tracks[id], the cached object might remain stale. Not sure
  // if/how we could prevent this.
  createTrack(trackId: string, trackInfo: TrackInfo) {
    const config = trackInfo.config as ChromeSliceTrackConfig;

    // TODO: But then why do we pass the trackInfo at all? I am a bit conflicted
    // here.
    assertTrue(trackInfo === globals.state.tracks[trackId]);

    return new ChromeSliceTrack(trackId, config);
  }


  private static inferTrackKindPriority(
      threadName?: string|null, tid?: number|null,
      pid?: number|null): TrackKindPriority {
    if (pid !== undefined && pid !== null && pid === tid) {
      return TrackKindPriority.MAIN_THREAD;
    }
    if (threadName === undefined || threadName === null) {
      return TrackKindPriority.ORDINARY;
    }

    switch (true) {
      case /.*RenderThread.*/.test(threadName):
        return TrackKindPriority.RENDER_THREAD;
      case /.*GPU completion.*/.test(threadName):
        return TrackKindPriority.GPU_COMPLETION;
      default:
        return TrackKindPriority.ORDINARY;
    }
  }
}

TrackRegistryV2.register(ChromeSliceTrackFactory);
