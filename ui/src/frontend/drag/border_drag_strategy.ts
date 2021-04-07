import {TimeScale} from '../time_scale';

import {DragStrategy} from './drag_strategy';

export class BorderDragStrategy extends DragStrategy {
  private pixelBounds: [number, number];
  private moveStart = false;

  constructor(timeScale: TimeScale, pixelBounds: [number, number]) {
    super(timeScale);
    this.pixelBounds = pixelBounds;
  }

  onDrag(x: number) {
    let tStart =
        this.timeScale.pxToTime(this.moveStart ? x : this.pixelBounds[0]);
    let tEnd =
        this.timeScale.pxToTime(!this.moveStart ? x : this.pixelBounds[1]);
    if (tStart > tEnd) {
      [tStart, tEnd] = [tEnd, tStart];
      this.moveStart = !this.moveStart;
    }
    super.updateGlobals(tStart, tEnd);
  }

  onDragStart(x: number) {
    this.moveStart =
        Math.abs(x - this.pixelBounds[0]) < Math.abs(x - this.pixelBounds[1]);
  }
}