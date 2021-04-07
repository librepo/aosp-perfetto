import {TimeSpan} from '../../common/time';
import {globals} from '../globals';
import {TimeScale} from '../time_scale';

import {DragStrategy} from './drag_strategy';

export class InnerDragStrategy extends DragStrategy {
  private dragStartPx = 0;
  private pixelBounds: [number, number];

  constructor(timeScale: TimeScale, pixelBounds: [number, number]) {
    super(timeScale);
    this.pixelBounds = pixelBounds;
  }

  onDrag(x: number) {
    if (this.timeScale === undefined) return;
    const move = x - this.dragStartPx;
    const tStart = this.timeScale.pxToTime(this.pixelBounds[0] + move);
    const tEnd = this.timeScale.pxToTime(this.pixelBounds[1] + move);
    const vizTime = new TimeSpan(tStart, tEnd);
    globals.frontendLocalState.updateVisibleTime(vizTime);
    globals.rafScheduler.scheduleRedraw();
  }

  onDragStart(x: number) {
    this.dragStartPx = x;
  }
}
