import {TimeSpan} from '../../common/time';
import {globals} from '../globals';
import {TimeScale} from '../time_scale';

import {DragStrategy} from './drag_strategy';

export class BorderDragStrategy extends DragStrategy {
  private pixelBounds: [number, number];
  private moveStart?: boolean;

  constructor(timeScale: TimeScale, pixelBounds: [number, number]) {
    super(timeScale);
    this.pixelBounds = pixelBounds;
  }

  onDrag(x: number) {
    if (this.timeScale === undefined || this.pixelBounds === undefined) return;
    let tStart =
        this.timeScale.pxToTime(this.moveStart ? x : this.pixelBounds[0]);
    let tEnd =
        this.timeScale.pxToTime(!this.moveStart ? x : this.pixelBounds[1]);
    if (tStart > tEnd) {
      [tStart, tEnd] = [tEnd, tStart];
      this.moveStart = !this.moveStart;
    }
    const vizTime = new TimeSpan(tStart, tEnd);
    globals.frontendLocalState.updateVisibleTime(vizTime);
    globals.rafScheduler.scheduleRedraw();
  }

  onDragStart(x: number) {
    if (this.timeScale === undefined) return;
    this.moveStart =
        Math.abs(x - this.pixelBounds[0]) < Math.abs(x - this.pixelBounds[1]);
  }
}