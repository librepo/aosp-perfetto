// Copyright (C) 2018 The Android Open Source Project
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

import {Duration, Time} from './time';
import {PreciseTime} from './precise_time';
import {PreciseTimeInterval} from '../frontend/precise_time_interval';

class PxSpan {
  readonly start: number;
  readonly end: number;

  constructor(start: number, end: number) {
    this.start = start;
    this.end = end;
  }

  get width(): number {
    return this.end - this.start;
  }
}

export class TimeScale {
  private _start: PreciseTime;
  readonly pxSpan: PxSpan;
  private _timeUnitsPerPx: number;

  constructor(window: PreciseTimeInterval, pxStart: number, pxEnd: number) {
    this.pxSpan = new PxSpan(pxStart, pxEnd);
    this._start = window.start;
    if (window.duration <= 0 || this.pxSpan.width <= 0) {
      this._timeUnitsPerPx = 1;
    } else {
      this._timeUnitsPerPx = window.duration / this.pxSpan.width;
    }
  }

  timeToPx(ts: Time): number {
    // WARNING: Number(bigint) can be surprisingly slow. Avoid in hotpath.
    const timeOffset = this._start.diffTime(ts);
    return this.pxSpan.start + timeOffset / this._timeUnitsPerPx;
  }

  hpTimeToPx(time: PreciseTime): number {
    const timeOffset = this._start.diff(time);
    return this.pxSpan.start + timeOffset / this._timeUnitsPerPx;
  }

  // Convert pixels to a high precision time object, which can be futher
  // converted to other time formats.
  pxToHpTime(px: number): PreciseTime {
    const timeOffset = (px - this.pxSpan.start) * this._timeUnitsPerPx;
    return this._start.addNumber(timeOffset);
  }

  durationToPx(dur: Duration): number {
    // WARNING: Number(bigint) can be surprisingly slow. Avoid in hotpath.
    return Duration.toNumber(dur) / this._timeUnitsPerPx;
  }

  /**
   * Return the equivalent time for a given number of pixels.
   * @param pxDelta Pixel delta.
   * @returns Time delta as a number. Seeing as our input is a number, there's
   * no point in returning anything with higher precision.
   */
  pxDeltaToDuration(pxDelta: number): number {
    return pxDelta * this._timeUnitsPerPx;
  }
}
