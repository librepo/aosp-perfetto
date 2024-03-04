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

import {assertTrue} from '../base/logging';
import {Duration, duration, Span, Time, time, TimeSpan} from '../base/time';
import {Actions} from '../common/actions';
import {
  HighPrecisionTime,
  TimeWindow,
} from '../common/high_precision_time';
import {
  Area,
  FrontendLocalState as FrontendState,
  Timestamped,
  VisibleState,
} from '../common/state';
import {raf} from '../core/raf_scheduler';

import {globals} from './globals';
import {ratelimit} from './rate_limiters';
import {PxSpan, TimeScale} from './time_scale';

interface Range {
  start?: number;
  end?: number;
}

function chooseLatest<T extends Timestamped>(current: T, next: T): T {
  if (next !== current && next.lastUpdate > current.lastUpdate) {
    // |next| is from state. Callers may mutate the return value of
    // this function so we need to clone |next| to prevent bad mutations
    // of state:
    return Object.assign({}, next);
  }
  return current;
}

const DEFAULT_VIEWPORT = TimeWindow.fromTime(Time.ZERO, Time.fromSeconds(10));
const MIN_DURATION = 10;

/**
 * State that is shared between several frontend components, but not the
 * controller. This state is updated at 60fps.
 */
export class Timeline {
  // TODO(stevegolton): there is some redundancy in the fact that both
  // |viewport| and a |timeScale| have a notion of time range. That should live
  // in one place only.
  private _viewport = DEFAULT_VIEWPORT;
  private _timeScale = new TimeScale(this._viewport, PxSpan.ZERO);

  // TODO(stevegolton): Remove this.
  private _windowSpan = PxSpan.ZERO;

  private _visibleState: VisibleState = {
    lastUpdate: 0,
    start: Time.ZERO,
    end: Time.fromSeconds(10),
    resolution: 1n,
  };

  /**
   * Apply a new viewport. The viewport is sanitized before use.
   * @param window The new viewport value to use.
   */
  setViewport(window: TimeWindow): void {
    const traceTime = globals.state.traceTime;
    const cropped = window
      .clampDuration(MIN_DURATION)
      .fitWithin(traceTime.start, traceTime.end);
    this._viewport = cropped;
    this._timeScale = new TimeScale(cropped, this._windowSpan);
    this.updateLocalState();
  }

  /**
   * Slide the viewport forwards or backward through time without changing its
   * duration.
   * If the resultant pan ends up pushing the viewport off the end of the trace
   * the viewport will be shifted back into range rather than being cropped,
   * which would change the duration.
   * @param delta The amount to pan by.
   */
  panViewport(delta: HighPrecisionTime): void {
    const panned = this._viewport.pan(delta);
    this.setViewport(panned);
  }

  /**
   * Resize the timeline, centered on a specific time.
   * @param ratio The amount to scale the duration by.
   * @param centerPoint Reference point to use as the center of the zoom.
   */
  zoomViewport(ratio: number, centerPoint: HighPrecisionTime) {
    const zoomed = this.viewport.zoom(ratio, centerPoint, MIN_DURATION);
    this.setViewport(zoomed);
  }

  // Given a timestamp, if |ts| is not currently in view move the view to
  // center |ts|, keeping the same zoom level.
  horizontalScrollToTs(ts: time): void {
    const visibleWindow = this.viewport;
    if (!visibleWindow.contains(ts)) {
      // TODO(hjd): This is an ugly jump, we should do a smooth pan instead.
      const newWindow = this._viewport.centerOn(ts);
      this.setViewport(newWindow);
    }
  }

  // Given a start and end timestamp (in ns), move the viewport to center this
  // range and zoom if necessary:
  // - If the new range is more than 50% of the viewport, zoom out to a level
  // where
  //   the range is 1/5 of the viewport.
  // - If the new range is already centered, update the zoom level for the
  // viewport
  //   to cover 1/5 of the viewport.
  // - Otherwise, preserve the zoom range.
  focusViewportOnSpan(start: time, end: time): void {
    const span = TimeWindow.fromTime(start, end);

    // If the range is too large to fit in the current zoom level, resize.
    if (span.duration > this.viewport.duration / 2) {
      const padded = span.pad(span.duration * 2);
      this.setViewport(padded);
    } else {
      // Calculate the new visible window preserving the zoom level.
      const newView = this.viewport.centerOnSpan(start, end);

      // If preserving the zoom doesn't change the viewport, update the zoom
      // level.
      if (newView.equal(this.viewport)) {
        const padded = span.pad(span.duration * 2);
        this.setViewport(padded);
      } else {
        this.setViewport(newView);
      }
    }
  }

  // Given a start and end time, shift and zoom to viewport so that the
  // specified span fills a fraction of the viewport described by |viewRatio|.
  fitViewportToSpan(start: time, end: time, viewRatio: number): void {
    if (viewRatio <= 0.0 || viewRatio > 1.0) {
      console.warn(
        'Invalid value for [viewRatio]. ' +
        'Value must be between 0.0 (exclusive) and 1.0 (inclusive).',
      );
      // Default to 50%.
      viewRatio = 0.5;
    }

    const spanDuration = Duration.toNumber(Time.diff(start, end));
    const paddingRatio = 1.0 - viewRatio;
    const paddingDuration = spanDuration * paddingRatio;
    const newWindow = this.viewport.pad(paddingDuration / 2);
    this.setViewport(newWindow);
  }

  // Whenever start/end px of the timeScale is changed, update
  // the resolution.
  // TODO(stevegolton): Remove this.
  updateWindowSize(pxStart: number, pxEnd: number): void {
    // Numbers received here can be negative or equal, but we should fix that
    // before updating the timescale.
    pxStart = Math.max(0, pxStart);
    pxEnd = Math.max(0, pxEnd);
    if (pxStart === pxEnd) pxEnd = pxStart + 1;
    this._windowSpan = new PxSpan(pxStart, pxEnd);
    this._timeScale = new TimeScale(this._viewport, this._windowSpan);
    this.updateLocalState();
  }

  mergeState(state: FrontendState): void {
    // This is unfortunately subtle. This class mutates this._visibleState.
    // Since we may not mutate |state| (in order to make immer's immutable
    // updates work) this means that we have to make a copy of the visibleState.
    // when updating it. We don't want to have to do that unnecessarily so
    // chooseLatest returns a shallow clone of state.visibleState *only* when
    // that is the newer state. All of these complications should vanish when
    // we remove this class.
    const previousVisibleState = this._visibleState;
    this._visibleState = chooseLatest(this._visibleState, state.visibleState);
    const visibleStateWasUpdated = previousVisibleState !== this._visibleState;
    if (visibleStateWasUpdated) {
      const viz = this._visibleState;
      const newWindow = TimeWindow.fromTime(viz.start, viz.end);
      this.setViewport(newWindow);
    }
  }

  // Get the time scale for the visible window
  // TODO(stevegolton): Remove this.
  get visibleTimeScale(): TimeScale {
    return this._timeScale;
  }

  // Get the bounds of the window in pixels
  // TODO(stevegolton): Remove this.
  get windowSpan(): PxSpan {
    return this._windowSpan;
  }

  get viewport(): TimeWindow {
    return this._viewport;
  }

  /**
   * A time span containing the range of time values which are (even partially)
   * visible.
   */
  get visibleTimeSpan(): Span<time, duration> {
    return new TimeSpan(
      this._viewport.start.toTime('floor'),
      this._viewport.end.toTime('ceil'),
    );
  }

  private ratelimitedUpdateVisible = ratelimit(() => {
    globals.dispatch(Actions.setVisibleTraceTime(this._visibleState));
  }, 50);

  private updateLocalState(): void {
    this._visibleState.lastUpdate = Date.now() / 1000;
    this._visibleState.start = this.viewport.start.toTime();
    this._visibleState.end = this.viewport.end.toTime();
    this._visibleState.resolution = globals.getCurResolution();
    this.ratelimitedUpdateVisible();
  }

  // TODO(stevegolton): Remove everything below here.

  // This is used to calculate the tracks within a Y range for area selection.
  areaY: Range = {};

  private _selectedArea?: Area;

  // Set the highlight box to draw
  selectArea(
    start: time, end: time,
    tracks = this._selectedArea ? this._selectedArea.tracks : []) {
    assertTrue(
      end >= start,
      `Impossible select area: start [${start}] >= end [${end}]`);
    this._selectedArea = {start, end, tracks};
    raf.scheduleFullRedraw();
  }

  deselectArea() {
    this._selectedArea = undefined;
    raf.scheduleRedraw();
  }

  get selectedArea(): Area|undefined {
    return this._selectedArea;
  }
}
