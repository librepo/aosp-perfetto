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

import {DiamondArray} from '../../base/renderer';
import {duration, time} from '../../base/time';
import {BasicAsyncTrack} from '../../common/basic_async_track';
import {colorForString} from '../../common/colorizer';
import {NUM, STR} from '../../common/query_result';
import {LIMIT, TrackData} from '../../common/track_data';
import {globals} from '../../frontend/globals';
import {
  EngineProxy,
  Plugin,
  PluginContext,
  PluginInfo,
  TracePluginContext,
  TrackRenderContext,
} from '../../public';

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

function nameToCol(name: string): number[] {
  const color = colorForString(name);
  const h = color.h;
  const s = Math.max(color.s - 20, 0);
  const l = Math.min(color.l + 10, 60);
  return hslToRgb(h / 360, s / 100, l / 100);
}

export interface Data extends TrackData {
  timestamps: BigInt64Array;
  names: string[];
}

export interface Config {
  cpu?: number;
}

const MARGIN = 2;
const RECT_HEIGHT = 18;
const TRACK_HEIGHT = (RECT_HEIGHT) + (2 * MARGIN);

class FtraceRawTrack extends BasicAsyncTrack {
  private startTime?: time;
  private diamonds?: DiamondArray;

  constructor(private engine: EngineProxy, private cpu: number) {
    super();
  }

  getHeight(): number {
    return TRACK_HEIGHT;
  }

  async onBoundsChange(
      ctx: TrackRenderContext, start: time, end: time,
      resolution: duration): Promise<void> {
    const excludeList = Array.from(globals.state.ftraceFilter.excludedNames);
    const excludeListSql = excludeList.map((s) => `'${s}'`).join(',');
    const cpuFilter = this.cpu === undefined ? '' : `and cpu = ${this.cpu}`;

    const queryRes = await this.engine.query(`
      select
        (cast(ts / ${resolution} as integer) * ${resolution}) - ${
        start} as tsQuant,
        type,
        name
      from ftrace_event
      where
        name not in (${excludeListSql}) and
        ts >= ${start} and ts <= ${end} ${cpuFilter}
      group by tsQuant
      order by tsQuant limit ${LIMIT};`);

    const {scene} = ctx;
    if (scene) {
      const rowCount = queryRes.numRows();

      if (!this.diamonds) {
        this.diamonds = new DiamondArray();
      }
      this.diamonds.diamondSize = RECT_HEIGHT;

      const it = queryRes.iter(
          {tsQuant: NUM, type: STR, name: STR},
      );

      this.diamonds.positions = new Float32Array(rowCount);
      this.diamonds.colors = new Uint8Array(rowCount * 3);

      for (let row = 0; it.valid(); it.next(), row++) {
        this.diamonds.positions[row] = it.tsQuant;
        this.diamonds.colors.set(nameToCol(it.name), row * 3);
      }

      this.diamonds.position.y = MARGIN + RECT_HEIGHT / 2;
      this.diamonds.needsUpdate = true;

      scene.clear();
      scene.addChild(this.diamonds);

      this.startTime = start;
    }
  }

  renderCanvas(ctx: TrackRenderContext): void {
    const {
      visibleTimeScale,
    } = globals.frontendLocalState;

    if (this.startTime === undefined) return;
    const {scene} = ctx;
    if (!scene) return;
    if (!this.diamonds) return;

    const pxPerNano = 1 / visibleTimeScale.nanosPerPx;

    const windowStart = visibleTimeScale.timeSpan.start;
    const relativeWindowStart = windowStart.subTime(this.startTime);
    const timeOffset = -relativeWindowStart.nanos;
    const offsetPx = timeOffset * pxPerNano;

    this.diamonds.position.x = offsetPx;
    this.diamonds.scale.x = pxPerNano;
  }
}

class FtraceRawPlugin implements Plugin {
  onActivate(_: PluginContext) {}

  async onTraceLoad(ctx: TracePluginContext): Promise<void> {
    const cpus = await this.lookupCpuCores(ctx.engine);
    for (const cpuNum of cpus) {
      const uri = `perfetto.FtraceRaw#cpu${cpuNum}`;

      ctx.addTrack({
        uri,
        displayName: `Ftrace Track for CPU ${cpuNum}`,
        trackFactory: () => {
          return new FtraceRawTrack(ctx.engine, cpuNum);
        },
      });
    }
  }

  private async lookupCpuCores(engine: EngineProxy): Promise<number[]> {
    const query = 'select distinct cpu from ftrace_event';

    const result = await engine.query(query);
    const it = result.iter({cpu: NUM});

    const cpuCores: number[] = [];

    for (; it.valid(); it.next()) {
      cpuCores.push(it.cpu);
    }

    return cpuCores;
  }
}

export const plugin: PluginInfo = {
  pluginId: 'perfetto.FtraceRaw',
  plugin: FtraceRawPlugin,
};
