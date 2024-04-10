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

import {Disposable} from '../base/disposable';
export {Store} from '../base/store';
import {Duration, Time} from '../base/time';
import {TimeInterval} from '../base/time_interval';
import {raf} from '../core/raf_scheduler';
import {globals} from '../frontend/globals';

export {EngineProxy} from '../trace_processor/engine';
export {
  LONG,
  LONG_NULL,
  NUM,
  NUM_NULL,
  STR,
  STR_NULL,
} from '../trace_processor/query_result';

type FetchTimeline<Data> = (
  start: Time,
  end: Time,
  resolution: Duration,
) => Promise<Data>;

// This helper provides the logic to call |doFetch()| only when more
// data is needed as the visible window is panned and zoomed about, and
// includes an FSM to ensure doFetch is not re-entered.
export class TimelineFetcher<Data> implements Disposable {
  private doFetch: FetchTimeline<Data>;

  private data_?: Data;

  // Timespan and resolution of the latest *request*. data_ may cover
  // a different time window.
  private latestTimespan: TimeInterval;
  private latestResolution: Duration;

  constructor(doFetch: FetchTimeline<Data>) {
    this.doFetch = doFetch;
    this.latestTimespan = TimeInterval.EMPTY;
    this.latestResolution = Duration.ZERO;
  }

  /**
   * Maybe load new data given the current viewport and track width.
   *
   * @param trackWidth The width of the track area, used to work out resolution.
   */
  async requestDataForCurrentViewport(trackWidth: number): Promise<void> {
    const currentTimeSpan = globals.timeline.viewport.timeInterval;
    const currentResolution = globals.getCurResolution(trackWidth);
    await this.requestData(currentTimeSpan, currentResolution);
  }

  async requestData(
    timespan: TimeInterval,
    resolution: Duration,
  ): Promise<void> {
    if (this.shouldLoadNewData(timespan, resolution)) {
      // Over request data, one page worth to the left and right.
      const start = Time.sub(timespan.start, timespan.duration);
      const end = Time.add(timespan.end, timespan.duration);
      this.latestTimespan = TimeInterval.fromEndpoints(start, end);
      this.latestResolution = resolution;
      await this.loadData();
    }
  }

  get data(): Data | undefined {
    return this.data_;
  }

  dispose() {
    this.data_ = undefined;
  }

  private shouldLoadNewData(
    timespan: TimeInterval,
    resolution: Duration,
  ): boolean {
    if (this.data_ === undefined) {
      return true;
    }

    if (timespan.start < this.latestTimespan.start) {
      return true;
    }

    if (timespan.end > this.latestTimespan.end) {
      return true;
    }

    if (resolution !== this.latestResolution) {
      return true;
    }

    return false;
  }

  private async loadData(): Promise<void> {
    const {start, end} = this.latestTimespan;
    const resolution = this.latestResolution;
    this.data_ = await this.doFetch(start, end, resolution);
    raf.scheduleRedraw();
  }
}
