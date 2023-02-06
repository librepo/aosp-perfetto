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

import {Vnode} from 'mithril';

import {assertExists} from '../../base/logging';
import {Actions} from '../../common/actions';
import {colorForString} from '../../common/colorizer';
import {hash} from '../../common/hash';
import {PluginContext} from '../../common/plugin_api';
import {NUM, STR} from '../../common/query_result';
import {fromNs, toNsCeil, toNsFloor} from '../../common/time';
import {TrackData} from '../../common/track_data';
import {LIMIT} from '../../common/track_data';
import {
  TrackController,
} from '../../controller/track_controller';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {FtraceStat, globals} from '../../frontend/globals';
import {PopupMenuButton, PopupMenuItem} from '../../frontend/popup_menu';
import {NewTrackArgs, Track} from '../../frontend/track';


export interface Data extends TrackData {
  // Total number of  events within [start, end], before any quantization.
  numEvents: number;

  // Below: data quantized by resolution and aggregated by event priority.
  timestamps: Float64Array;

  names: string[];
}

export interface Config {}

export const FTRACE_RAW_TRACK_KIND = 'FTraceRawTrack';

const MARGIN = 2;
const RECT_HEIGHT = 4;
const NTRACKS = 10;
const EVT_PX = 2;  // Width of an event tick in pixels.
const TRACK_HEIGHT = (RECT_HEIGHT * NTRACKS) + (2 * MARGIN);

class FTraceRawTrackController extends TrackController<Config, Data> {
  static readonly kind = FTRACE_RAW_TRACK_KIND;

  async onBoundsChange(start: number, end: number, resolution: number):
      Promise<Data> {
    const startNs = toNsFloor(start);
    const endNs = toNsCeil(end);

    // |resolution| is in s/px the frontend wants.
    const quantNs = toNsCeil(resolution);

    const blacklist = Array.from(globals.state.ftraceEventBlacklist);
    const blSql =
        blacklist.map((eventName: string) => `name != '${eventName}'`);
    blSql.push(`ts >= ${startNs} and ts <= ${endNs}`);

    const filterExpr = blSql.join(' and ');

    const queryRes = await this.query(`
      select
        cast(ts / ${quantNs} as integer) * ${quantNs} as tsQuant,
        type,
        count(type) as numEvents,
        name
      from raw
      where ${filterExpr}
      group by tsQuant
      order by tsQuant limit ${LIMIT};`);

    const rowCount = queryRes.numRows();
    const result = {
      start,
      end,
      resolution,
      length: rowCount,
      numEvents: 0,
      timestamps: new Float64Array(rowCount),
      names: [],
    } as Data;

    const it = queryRes.iter(
        {tsQuant: NUM, type: STR, numEvents: NUM, name: STR},
    );
    for (let row = 0; it.valid(); it.next(), row++) {
      result.timestamps[row] = fromNs(it.tsQuant);
      result.names[row] = it.name;
      result.numEvents += it.numEvents;
    }
    return result;
  }
}

export class FTraceRawTrack extends Track<Config, Data> {
  static readonly kind = FTRACE_RAW_TRACK_KIND;
  constructor(args: NewTrackArgs) {
    super(args);
  }

  static create(args: NewTrackArgs): FTraceRawTrack {
    return new FTraceRawTrack(args);
  }

  getHeight(): number {
    return TRACK_HEIGHT;
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    const {timeScale, visibleWindowTime} = globals.frontendLocalState;

    const data = this.data();

    if (data === undefined) return;  // Can't possibly draw anything.

    const dataStartPx = timeScale.timeToPx(data.start);
    const dataEndPx = timeScale.timeToPx(data.end);
    const visibleStartPx = timeScale.timeToPx(visibleWindowTime.start);
    const visibleEndPx = timeScale.timeToPx(visibleWindowTime.end);

    checkerboardExcept(
        ctx,
        this.getHeight(),
        visibleStartPx,
        visibleEndPx,
        dataStartPx,
        dataEndPx);

    const quantWidth =
        Math.max(EVT_PX, timeScale.deltaTimeToPx(data.resolution));

    for (let i = 0; i < data.timestamps.length; i++) {
      const name = data.names[i];
      const color = colorForString(name);
      const hsl = `hsl(${color.h}, ${color.s}%, ${color.l}%)`;
      ctx.fillStyle = hsl;
      const px = Math.floor(timeScale.timeToPx(data.timestamps[i]));
      const row = hash(name, NTRACKS);
      const offset = row * RECT_HEIGHT;
      ctx.fillRect(px, MARGIN + offset, quantWidth, RECT_HEIGHT);
    }
  }

  getContextMenu(): Vnode<any, {}>|null {
    if (!globals.ftraceCounters) {
      return null;
    }
    const counters = assertExists(globals.ftraceCounters);
    const eventBL = globals.state.ftraceEventBlacklist;
    console.log(eventBL);
    const items: PopupMenuItem[] = counters.map(({name, count}: FtraceStat) => {
      const onoff: string = eventBL.has(name) ? '[HIDDEN]' : '';
      return {
        itemType: 'regular',
        text: `${onoff} ${name} [${count}]`,
        callback: () => this.toggle(name),
      };
    });
    return m(PopupMenuButton, {
      icon: 'filter_list_alt',
      props: {class: 'track-button show'},
      items,
    });
  }

  toggle(eventName: string) {
    const eventBL = globals.state.ftraceEventBlacklist;
    const blacklisted = eventBL.has(eventName);
    globals.dispatchMultiple([
      Actions.updateFtraceBlacklist({name: eventName, append: !blacklisted}),
      Actions.requestTrackReload({}),
    ]);
  }
}

function activate(ctx: PluginContext) {
  ctx.registerTrack(FTraceRawTrack);
  ctx.registerTrackController(FTraceRawTrackController);
}

export const plugin = {
  pluginId: 'perfetto.FTraceRaw',
  activate,
};
