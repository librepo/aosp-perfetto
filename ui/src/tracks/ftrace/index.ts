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

import {colorForFtrace, ColorScheme} from '../../common/colorizer';
import {globals} from '../../frontend/globals';
import {NamedSliceTrack} from '../../frontend/named_slice_track';
import {
  SLICE_LAYOUT_FLAT_DEFAULTS,
  SliceLayout,
} from '../../frontend/slice_layout';
import {NewTrackArgs} from '../../frontend/track';
import {
  EngineProxy,
  Plugin,
  PluginContext,
  PluginContextTrace,
  PluginDescriptor,
  Slice,
} from '../../public';
import {NUM} from '../../trace_processor/query_result';

export const FTRACE_RAW_TRACK_KIND = 'FtraceRawTrack';

export class FtraceTrackV2 extends NamedSliceTrack {
  protected sliceLayout: SliceLayout = {...SLICE_LAYOUT_FLAT_DEFAULTS};

  constructor(args: NewTrackArgs, private cpu: number) {
    super(args);
  }

  getSqlSource(): string {
    const excludeList = Array.from(globals.state.ftraceFilter.excludedNames);
    const excludeListSql = excludeList.map((s) => `'${s}'`).join(',');

    return `select
      id,
      ts,
      0 as dur,
      0 as depth,
      ifnull(name, '') as name
    from ftrace_event
    where cpu = ${this.cpu} and name not in (${excludeListSql})`;
  }

  onUpdatedSlices(slices: Slice[]) {
    for (const slice of slices) {
      slice.isHighlighted = (slice === this.hoveredSlice);
    }
  }

  onSliceClick() {
    // Purposely override this function and do nothing.
  }

  protected getSliceColor(name: string): ColorScheme {
    return colorForFtrace(name);
  }

  protected drawInstantEvent(
      ctx: CanvasRenderingContext2D, x: number, y: number, h: number) {
    // Draw a diamond
    const sideLen = h / Math.sqrt(2);
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(Math.PI / 4);
    ctx.fillRect(0, 0, sideLen, sideLen);
    ctx.restore();
  }
}

class FtraceRawPlugin implements Plugin {
  onActivate(_: PluginContext) {}

  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    const cpus = await this.lookupCpuCores(ctx.engine);
    for (const cpuNum of cpus) {
      const uri = `perfetto.FtraceRaw#cpu${cpuNum}`;

      ctx.registerStaticTrack({
        uri,
        displayName: `Ftrace Track for CPU ${cpuNum}`,
        kind: FTRACE_RAW_TRACK_KIND,
        cpu: cpuNum,
        track: ({trackKey}) => {
          return new FtraceTrackV2({engine: ctx.engine, trackKey}, cpuNum);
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

export const plugin: PluginDescriptor = {
  pluginId: 'perfetto.FtraceRaw',
  plugin: FtraceRawPlugin,
};
