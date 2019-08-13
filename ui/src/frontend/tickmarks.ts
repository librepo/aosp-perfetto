// Copyright (C) 2019 The Android Open Source Project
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
import {SearchSummary} from '../common/search_data';

import {globals} from './globals';
import {TRACK_SHELL_WIDTH} from './track_constants';

export function renderTrackTickmarks(
    ctx: CanvasRenderingContext2D, trackHeight: number, trackId: string) {
  const data = getTrackSearchResults(trackId);
  drawTickmarks(ctx, data, trackHeight - 4);
}

function getTrackSearchResults(_trackId: string): SearchSummary {
  // TODO(taylori): Get real data with track id
  const all: number[] = [...Array.from<number>({length: 100}).keys()];
  const data: SearchSummary = {
    tsStarts:
        new Float64Array(all.filter(i => i % 2 === 0).map(i => i + 261187)),
    tsEnds: new Float64Array(all.filter(i => i % 2 === 1).map(i => i + 261187)),
    count: new Uint8Array(
        Array.from({length: 50}, () => Math.floor(Math.random() * 10))),
  };
  return data;
}

export function drawTickmarks(
    ctx: CanvasRenderingContext2D,
    data: SearchSummary,
    startingHeight: number) {
  const {timeScale, visibleWindowTime} = globals.frontendLocalState;
  const maxCount = Math.max(...data.count);
  const colorInterval = 40 / maxCount;
  for (let i = 0; i < data.tsStarts.length; i++) {
    const tStart = data.tsStarts[i];
    const tEnd = data.tsEnds[i];
    const count = data.count[i];
    if (tEnd <= visibleWindowTime.start || tStart >= visibleWindowTime.end) {
      continue;
    }
    const rectStart = timeScale.timeToPx(tStart) + TRACK_SHELL_WIDTH;
    const rectEnd = timeScale.timeToPx(tEnd) + TRACK_SHELL_WIDTH;
    ctx.fillStyle =
        `hsl(59, 100%, ${50 + (Math.round(colorInterval * count))}%)`;
    ctx.fillRect(rectStart, startingHeight - 4, rectEnd - rectStart, 3);
  }
}