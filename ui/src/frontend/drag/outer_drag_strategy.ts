import {DragStrategy} from './drag_strategy';

export class OuterDragStrategy extends DragStrategy {
  private dragStartPx = 0;

  onDrag(x: number) {
    let tStart = this.timeScale.pxToTime(this.dragStartPx);
    let tEnd = this.timeScale.pxToTime(x);
    if (tStart > tEnd) [tStart, tEnd] = [tEnd, tStart];
    super.updateGlobals(tStart, tEnd);
  }

  onDragStart(x: number) {
    this.dragStartPx = x;
  }
}