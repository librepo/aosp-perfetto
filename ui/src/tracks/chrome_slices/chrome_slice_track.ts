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
import {Actions} from '../../common/actions';
import {
  Color,
  hslForSlice,
} from '../../common/colorizer';
import {Engine} from '../../common/engine';
import {NUM, NUM_NULL, STR, STR_NULL} from '../../common/query_result';
import {SCROLLING_TRACK_GROUP} from '../../common/state';
import {globals} from '../../frontend/globals';
import {OnSliceOverArgs, Slice, SliceTrack} from '../slice_track';
import {TrackFactory, TrackRegistryV2} from '../track_registry';
import {TrackInfo, TrackKindPriority} from '../track_types';

import {
  CHROME_SLICE_TRACK_KIND,
  Config as ChromeSliceTrackConfig,
  SLICE_TRACK_KIND
} from './common';

// TODOs:
// - Colors seem off.
// - instant events.
// - incomplete slices.
// - Chevron.
// - cpu ratio / threadDur.

// Extend the slice type.
interface ChromeSlice extends Slice {
  baseColor: Color;
}

// Extend the column spec.
const CHROME_SLICE_ROW_SPEC = {
  // Base columns.
  // TODO: it's a bit annoying that we have to repeat them. But at least this is
  // type-checked. If you remove "ts" the template matching below will fail.
  // probably it's fine.
  tsq: NUM,
  ts: NUM,
  dur: NUM,
  id: NUM,
  depth: NUM,

  // Impl-specific columns.
  name: STR,
};

type ChromeSliceSqlSpec = typeof CHROME_SLICE_ROW_SPEC;

class ChromeSliceTrack extends SliceTrack<ChromeSlice, ChromeSliceSqlSpec> {
  private sqlTrackId: number;
  private hoveredSliceName?: string;

  constructor(trackId: string, config: ChromeSliceTrackConfig) {
    super(trackId, 'crslice');
    this.sqlTrackId = config.trackId;  // It's != trackId.
  }

  buildViewSqlStatement(tableName: string): string {
    return `create view ${tableName} as
        select ts, dur, id, depth, ifnull(name, '') as name
        from slice where track_id = ${this.sqlTrackId}`;
  }

  // This is used by the base class to call iter().
  getRowSpec() {
    return CHROME_SLICE_ROW_SPEC;
  }

  // Converts a SQL result row to an "Impl" Slice.
  rowToSlice(row: ChromeSliceSqlSpec, slice: Slice): ChromeSlice {
    // Ignore PIDs or arguments for the sake of hashing.
    const nameForHashing = row.name.replace(/( )?\d+/g, '');
    const hsl = hslForSlice(nameForHashing, /*isSelected=*/ false);
    // We cache the color so we hash only once per query.
    const baseColor: Color = {h: hsl[0], s: hsl[1], l: hsl[2]};
    return {...slice, title: row.name, baseColor};
  }

  onSliceOver(args: OnSliceOverArgs<ChromeSlice>) {
    const slice = args.slice;
    // TODO this should have a global slice title hovering. Right now we
    // seem to highlight slices with the same name only within the same track.

    globals.dispatch(Actions.setHighlightedSliceId({sliceId: slice.id}));
    // TODO: tooltip would be nice but we need to update drawTrackHoverTooltip()
    // because right now it does full height drawing.
    // args.tooltip = [slice.title];
    this.hoveredSliceName = slice.title;
  }

  onSliceOut() {
    globals.dispatch(Actions.setHighlightedSliceId({sliceId: -1}));
    this.hoveredSliceName = undefined;
  }

  onSliceClick(slice: ChromeSlice) {
    globals.makeSelection(Actions.selectChromeSlice({
      id: slice.id,
      trackId: this.trackId,
      table: 'slice',  // TODO figure out namespace this.config.namespace
    }));
  }

  // This should be called roughly one per state change. Right now is called on
  // every frame, but we shoudn't rely on that.
  prepareSlices(slices: ChromeSlice[]) {
    for (const slice of slices) {
      const isHovering = globals.state.highlightedSliceId === slice.id ||
          this.hoveredSliceName === slice.title;
      slice.color = slice.baseColor;
      if (isHovering) {
        slice.color = {h: slice.baseColor.h, s: slice.baseColor.s, l: 30};
      }
    }
  }

  // TODO: this I would love to go away. It really only deals with the arrows
  // for sched latency.
  onRenderCanvas(_ctx: CanvasRenderingContext2D, _selectedSlice?: ChromeSlice) {

  }
}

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
