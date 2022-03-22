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

import {searchSegment} from '../../base/binary_search';
import {assertTrue} from '../../base/logging';
import {hueForCpu} from '../../common/colorizer';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {globals} from '../../frontend/globals';
import {NewTrackArgs, Track} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';

import {
  Config,
  CPU_FREQ_TRACK_KIND,
  Data,
} from './common';

// 0.5 Makes the horizontal lines sharp.
const MARGIN_TOP = 4.5;
const RECT_HEIGHT = 20;
const DESAT_RED = 3;

class CpuFreqTrack extends Track<Config, Data> {
  static readonly kind = CPU_FREQ_TRACK_KIND;
  static create(args: NewTrackArgs): CpuFreqTrack {
    return new CpuFreqTrack(args);
  }

  private mousePos = {x: 0, y: 0};
  private hoveredValue: number|undefined = undefined;
  private hoveredTs: number|undefined = undefined;
  private hoveredTsEnd: number|undefined = undefined;
  private hoveredIdle: number|undefined = undefined;
  private hoveredMinLimit: number|undefined = undefined;
  private hoveredMaxLimit: number|undefined = undefined;

  constructor(args: NewTrackArgs) {
    super(args);
  }

  getHeight() {
    return MARGIN_TOP + RECT_HEIGHT;
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    // TODO: fonts and colors should come from the CSS and not hardcoded here.
    const {timeScale, visibleWindowTime} = globals.frontendLocalState;
    const data = this.data();

    if (data === undefined ||
        (data.freqIdleTimestamps.length === 0 && data.minLimitsLength === 0 &&
         data.maxLimitsLength === 0)) {
      // Can't possibly draw anything.
      return;
    }

    assertTrue(data.freqIdleTimestamps.length === data.lastFreqKHz.length);
    assertTrue(data.freqIdleTimestamps.length === data.minFreqKHz.length);
    assertTrue(data.freqIdleTimestamps.length === data.maxFreqKHz.length);
    assertTrue(data.freqIdleTimestamps.length === data.lastIdleValues.length);

    const endPx = timeScale.timeToPx(visibleWindowTime.end);
    const zeroY = MARGIN_TOP + RECT_HEIGHT;

    // Quantize the Y axis to quarters of powers of tens (7.5K, 10K, 12.5K).
    let yMax = data.maximumValue;
    const kUnits = ['', 'K', 'M', 'G', 'T', 'E'];
    const exp = Math.ceil(Math.log10(Math.max(yMax, 1)));
    const pow10 = Math.pow(10, exp);
    yMax = Math.ceil(yMax / (pow10 / 4)) * (pow10 / 4);
    const unitGroup = Math.floor(exp / 3);
    const num = yMax / Math.pow(10, unitGroup * 3);
    // The values we have for cpufreq are in kHz so +1 to unitGroup.
    const yLabel = `${num} ${kUnits[unitGroup + 1]}Hz`;

    // Draw the CPU frequency graph.
    const hue = hueForCpu(this.config.cpu);
    let saturation = 45;
    if (globals.state.hoveredUtid !== -1) {
      saturation = 0;
    }
    ctx.fillStyle = `hsl(${hue}, ${saturation}%, 70%)`;
    ctx.strokeStyle = `hsl(${hue}, ${saturation}%, 55%)`;

    const calculateX = (timestamp: number) => {
      return Math.floor(timeScale.timeToPx(timestamp));
    };
    const calculateY = (value: number) => {
      return zeroY - Math.round((value / yMax) * RECT_HEIGHT);
    };

    const [rawStartIdx,] =
      searchSegment(data.freqIdleTimestamps, visibleWindowTime.start);
    const startIdx = rawStartIdx === -1 ? 0 : rawStartIdx;

    const [, rawEndIdx] =
        searchSegment(data.freqIdleTimestamps, visibleWindowTime.end);
    const endIdx =
        rawEndIdx === -1 ? data.freqIdleTimestamps.length : rawEndIdx;

    ctx.beginPath();
    ctx.moveTo(
        Math.max(calculateX(data.freqIdleTimestamps[startIdx]), 0), zeroY);

    let lastDrawnY = zeroY;
    for (let i = startIdx; i < endIdx; i++) {
      const x = calculateX(data.freqIdleTimestamps[i]);

      const minY = calculateY(data.minFreqKHz[i]);
      const maxY = calculateY(data.maxFreqKHz[i]);
      const lastY = calculateY(data.lastFreqKHz[i]);

      ctx.lineTo(x, lastDrawnY);
      if (minY === maxY) {
        assertTrue(lastY === minY);
        ctx.lineTo(x, lastY);
      } else {
        ctx.lineTo(x, minY);
        ctx.lineTo(x, maxY);
        ctx.lineTo(x, lastY);
      }
      lastDrawnY = lastY;
    }
    // Find the end time for the last frequency event and then draw
    // down to zero to show that we do not have data after that point.
    const finalX = Math.min(calculateX(data.maxTsEnd), endPx);
    ctx.lineTo(finalX, lastDrawnY);
    ctx.lineTo(finalX, zeroY);
    ctx.lineTo(endPx, zeroY);
    ctx.closePath();
    ctx.fill();
    ctx.stroke();

    // Draw CPU idle rectangles that overlay the CPU freq graph.
    ctx.fillStyle = `rgba(240, 240, 240, 1)`;

    for (let i = 0; i < data.lastIdleValues.length; i++) {
      if (data.lastIdleValues[i] < 0) {
        continue;
      }

      // We intentionally don't use the floor function here when computing x
      // coordinates. Instead we use floating point which prevents flickering as
      // we pan and zoom; this relies on the browser anti-aliasing pixels
      // correctly.
      const x = timeScale.timeToPx(data.freqIdleTimestamps[i]);
      const xEnd = i === data.lastIdleValues.length - 1 ?
          finalX :
          timeScale.timeToPx(data.freqIdleTimestamps[i + 1]);

      const width = xEnd - x;
      const height = calculateY(data.lastFreqKHz[i]) - zeroY;

      ctx.fillRect(x, zeroY, width, height);
    }

    // Write the Y scale on the top left corner.
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.fillRect(0, 0, 42, 18);
    ctx.fillStyle = '#666';
    ctx.textAlign = 'left';
    ctx.fillText(`${yLabel}`, 4, 14);

    // const limitHue = DESAT_RED; //hueForCpu(this.config.cpu);
    // if (data.minLimitsLength > 0 || data.maxLimitsLength > 0) {
    //   console.log('for cpu: ' + this.config.cpu + ', data: ' +
    //   JSON.stringify(data));
    // }
    ctx.strokeStyle = `hsl(${DESAT_RED}, 70%, 50%)`;
    ctx.beginPath();
    for (let i = 0; i < data.minLimitsLength - 1; i++) {
      const x1 = calculateX(data.minLimitsTimestamps[i]);
      const x2 = calculateX(data.minLimitsTimestamps[i + 1]);
      const y1 = calculateY(data.minLimitsValues[i]);
      const y2 = calculateY(data.minLimitsValues[i + 1]);
      ctx.moveTo(x1, y1);
      ctx.lineTo(x2, y1);
      ctx.lineTo(x2, y2);
      // console.log("min drawing a line from: " + x1 + ", " + y1 + ", to: " +
      // x2 + ", " + y2);
    }
    ctx.lineTo(
        endPx, calculateY(data.minLimitsValues[data.minLimitsLength - 1]));
    ctx.stroke();

    ctx.beginPath();
    for (let i = 0; i < data.maxLimitsLength - 1; i++) {
      const x1 = calculateX(data.maxLimitsTimestamps[i]);
      const x2 = calculateX(data.maxLimitsTimestamps[i + 1]);
      const y1 = calculateY(data.maxLimitsValues[i]);
      const y2 = calculateY(data.maxLimitsValues[i + 1]);
      ctx.moveTo(x1, y1);
      ctx.lineTo(x2, y1);
      ctx.lineTo(x2, y2);
      // console.log("max drawing a line from: " + x1 + ", " + y1 + ", to: " +
      // x2 + ", " + y2);
    }
    ctx.lineTo(
        endPx, calculateY(data.maxLimitsValues[data.maxLimitsLength - 1]));
    ctx.stroke();

    ctx.font = '10px Roboto Condensed';
    const textRows = [];
    if (this.hoveredValue !== undefined && this.hoveredTs !== undefined) {
      let freqIdleText = `${this.hoveredValue.toLocaleString()}kHz`;

      ctx.fillStyle = `hsl(${hue}, 45%, 75%)`;
      ctx.strokeStyle = `hsl(${hue}, 45%, 45%)`;

      const xStart = Math.floor(timeScale.timeToPx(this.hoveredTs));
      const xEnd = this.hoveredTsEnd === undefined ?
          endPx :
          Math.floor(timeScale.timeToPx(this.hoveredTsEnd));
      const y = zeroY - Math.round((this.hoveredValue / yMax) * RECT_HEIGHT);

      // Highlight line.
      ctx.beginPath();
      ctx.moveTo(xStart, y);
      ctx.lineTo(xEnd, y);
      ctx.lineWidth = 3;
      ctx.stroke();
      ctx.lineWidth = 1;

      // Draw change marker.
      ctx.beginPath();
      ctx.arc(xStart, y, 3 /*r*/, 0 /*start angle*/, 2 * Math.PI /*end angle*/);
      ctx.fill();
      ctx.stroke();

      // Display idle value if current hover is idle.
      if (this.hoveredIdle !== undefined && this.hoveredIdle !== -1) {
        // Display the idle value +1 to be consistent with catapult.
        freqIdleText += ` (Idle: ${(this.hoveredIdle + 1).toLocaleString()})`;
      }
      textRows.push(freqIdleText);
    }
    let textLimits = '';
    if (this.hoveredMinLimit !== undefined) {
      textLimits +=
          `Minimum frequency: ${this.hoveredMinLimit.toLocaleString()}kHz `;
    }
    if (this.hoveredMaxLimit !== undefined) {
      textLimits +=
          `Maximum frequency: ${this.hoveredMaxLimit.toLocaleString()}kHz`;
    }
    if (textLimits) {
      textRows.push(textLimits);
    }
    console.log('textRows: ' + JSON.stringify(textRows));
    if (textRows.length) {
      // Draw the tooltip.
      this.drawTrackHoverTooltip(
          ctx,
          this.mousePos,
          textRows[0],
          textRows.length === 2 ? textRows[1] : undefined);
    }

    // If the cached trace slices don't fully cover the visible time range,
    // show a gray rectangle with a "Loading..." label.
    checkerboardExcept(
        ctx,
        this.getHeight(),
        timeScale.timeToPx(visibleWindowTime.start),
        timeScale.timeToPx(visibleWindowTime.end),
        timeScale.timeToPx(data.start),
        timeScale.timeToPx(data.end));
  }

  onMouseMove(pos: {x: number, y: number}) {
    const data = this.data();
    if (data === undefined) return;
    this.mousePos = pos;
    const {timeScale} = globals.frontendLocalState;
    const time = timeScale.pxToTime(pos.x);

    const [left, right] = searchSegment(data.freqIdleTimestamps, time);
    this.hoveredTs = left === -1 ? undefined : data.freqIdleTimestamps[left];
    this.hoveredTsEnd =
        right === -1 ? undefined : data.freqIdleTimestamps[right];
    this.hoveredValue = left === -1 ? undefined : data.lastFreqKHz[left];
    this.hoveredIdle = left === -1 ? undefined : data.lastIdleValues[left];

    const [leftMin, _] = searchSegment(data.minLimitsTimestamps, time);
    this.hoveredMinLimit =
        leftMin === -1 ? undefined : data?.minLimitsValues[leftMin];
    const [leftMax, __] = searchSegment(data.maxLimitsTimestamps, time);
    this.hoveredMaxLimit =
        leftMax === -1 ? undefined : data?.maxLimitsValues[leftMax];
  }

  onMouseOut() {
    this.hoveredValue = undefined;
    this.hoveredTs = undefined;
    this.hoveredTsEnd = undefined;
    this.hoveredIdle = undefined;
    this.hoveredMinLimit = undefined;
    this.hoveredMaxLimit = undefined;
  }
}

trackRegistry.register(CpuFreqTrack);
