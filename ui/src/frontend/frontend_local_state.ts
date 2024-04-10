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
import {Duration, Time} from '../base/time';
import {Actions} from '../common/actions';
import {
  Area,
  FrontendLocalState as FrontendState,
  Timestamped,
  VisibleState,
} from '../common/state';
import {raf} from '../core/raf_scheduler';

import {globals} from './globals';
import {ratelimit} from './rate_limiters';
import {TimeScale} from '../base/time_scale';
import {PreciseTimeInterval} from './precise_time_interval';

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

const DEFAULT_VIEWPORT = PreciseTimeInterval.fromIntegerEndpoints(
  Time.ZERO,
  Time.fromSeconds(10),
);
const MIN_DURATION = 1;

/**
 * State that is shared between several frontend components, but not the
 * controller. This state is updated at 60fps.
 */
export class Timeline {
  // TODO(stevegolton): there is some redundancy in the fact that both
  // |viewport| and a |timeScale| have a notion of time range. That should live
  // in one place only.
  private _viewport = DEFAULT_VIEWPORT;
  private _timeScale = new TimeScale(this._viewport, 0, 0);

  // TODO(stevegolton): Remove this.
  private _windowSpan: [number, number] = [0, 0];

  private _visibleState: VisibleState = {
    lastUpdate: 0,
    start: Time.ZERO,
    end: Time.fromSeconds(10),
  };

  /**
   * Apply a new viewport. The viewport is sanitized before use.
   * @param window The new viewport value to use.
   */
  setViewport(window: PreciseTimeInterval): void {
    const traceTime = globals.state.traceTime;
    const cropped = window
      .ensureMinDuration(MIN_DURATION)
      .fitWithin(traceTime.start, traceTime.end);
    this._viewport = cropped;
    this._timeScale = new TimeScale(cropped, ...this._windowSpan);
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
  panViewport(delta: number): void {
    const panned = this._viewport.translate(delta);
    this.setViewport(panned);
  }

  /**
   * Resize the timeline, centered on a specific time.
   * @param ratio The amount to scale the duration by.
   * @param center Reference point to use as the center of the zoom.
   */
  zoomViewport(ratio: number, center: number) {
    const centerTime = this.viewport.lerp(center);
    const zoomed = this.viewport.scale(ratio, centerTime, MIN_DURATION);
    this.setViewport(zoomed);
  }

  // Given a timestamp, if |ts| is not currently in view move the view to
  // center |ts|, keeping the same zoom level.
  horizontalScrollToTs(ts: Time): void {
    const visibleWindow = this.viewport;
    if (!visibleWindow.contains(ts)) {
      // TODO(hjd): This is an ugly jump, we should do a smooth pan instead.
      const newWindow = this._viewport.centerOnTime(ts);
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
  focusViewportOnSpan(start: Time, end: Time): void {
    const span = PreciseTimeInterval.fromIntegerEndpoints(start, end);

    // If the range is too large to fit in the current zoom level, resize.
    if (span.duration > this.viewport.duration / 2) {
      const padded = span.expand(span.duration * 2);
      this.setViewport(padded);
    } else {
      // Calculate the new visible window preserving the zoom level.
      const newView = this.viewport.centerOnSpan(start, end);

      // If preserving the zoom doesn't change the viewport, update the zoom
      // level.
      if (newView.equals(this.viewport)) {
        const padded = span.expand(span.duration * 2);
        this.setViewport(padded);
      } else {
        this.setViewport(newView);
      }
    }
  }

  // Given a start and end time, shift and zoom to viewport so that the
  // specified span fills a fraction of the viewport described by |viewRatio|.
  fitViewportToSpan(start: Time, end: Time, viewRatio: number): void {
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
    const newWindow = this.viewport.expand(paddingDuration / 2);
    this.setViewport(newWindow);
  }

  // Whenever start/end px of the timeScale is changed, update
  // the resolution.
  // TODO(stevegolton): Remove this.
  updateWindowSpan(pxStart: number, pxEnd: number): void {
    // Numbers received here can be negative or equal, but we should fix that
    // before updating the timescale.
    pxStart = Math.max(0, pxStart);
    pxEnd = Math.max(0, pxEnd);
    if (pxStart === pxEnd) pxEnd = pxStart + 1;
    this._windowSpan = [pxStart, pxEnd];
    this._timeScale = new TimeScale(this._viewport, ...this._windowSpan);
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
      const newWindow = PreciseTimeInterval.fromIntegerEndpoints(
        viz.start,
        viz.end,
      );
      this.setViewport(newWindow);
    }
  }

  // Get the time scale for the visible window.
  //
  // TODO(stevegolton): This concept is only relevant to ViewerPage, but is
  // stored here on this global object for convenience. This and the window span
  // should be stored in ViewerPage and passed to panels/tracks as required.
  get visibleTimeScale(): TimeScale {
    return this._timeScale;
  }

  // Get the bounds of the window in pixels
  // TODO(stevegolton): Remove this.
  get windowSpan(): [number, number] {
    return this._windowSpan;
  }

  get viewport(): PreciseTimeInterval {
    return this._viewport;
  }

  private ratelimitedUpdateVisible = ratelimit(() => {
    globals.dispatch(Actions.setVisibleTraceTime(this._visibleState));
  }, 50);

  private updateLocalState(): void {
    this._visibleState.lastUpdate = Date.now() / 1000;
    const visibleTimeSpan = this._viewport.timeInterval;
    this._visibleState.start = visibleTimeSpan.start;
    this._visibleState.end = visibleTimeSpan.end;
    this.ratelimitedUpdateVisible();
  }

  // TODO(stevegolton): Remove everything below here.

  // This is used to calculate the tracks within a Y range for area selection.
  areaY: Range = {};

  private _selectedArea?: Area;

  // Set the highlight box to draw
  selectArea(
    start: Time,
    end: Time,
    tracks = this._selectedArea ? this._selectedArea.tracks : [],
  ) {
    assertTrue(
      end >= start,
      `Impossible select area: start [${start}] >= end [${end}]`,
    );
    this._selectedArea = {start, end, tracks};
    raf.scheduleFullRedraw();
  }

  deselectArea() {
    this._selectedArea = undefined;
    raf.scheduleRedraw();
  }

  get selectedArea(): Area | undefined {
    return this._selectedArea;
  }
}
