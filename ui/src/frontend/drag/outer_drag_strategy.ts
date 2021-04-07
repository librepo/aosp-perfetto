import {TimeSpan} from '../../common/time';
import {globals} from '../globals';

import {DragStrategy} from './drag_strategy';

export class OuterDragStrategy extends DragStrategy {
  private dragStartPx = 0;

  onDrag(x: number) {
    if (this.timeScale === undefined) return;
    let tStart = this.timeScale.pxToTime(this.dragStartPx);
    let tEnd = this.timeScale.pxToTime(x);
    if (tStart > tEnd) [tStart, tEnd] = [tEnd, tStart];
    const vizTime = new TimeSpan(tStart, tEnd);
    globals.frontendLocalState.updateVisibleTime(vizTime);
    globals.rafScheduler.scheduleRedraw();
  }

  onDragStart(x: number) {
    this.dragStartPx = x;
  }
}