import {TimeSpan} from '../../common/time';
import {globals} from '../globals';
import {TimeScale} from '../time_scale';

export abstract class DragStrategy {
  protected timeScale: TimeScale;

  constructor(timeScale: TimeScale) {
    this.timeScale = timeScale;
  }

  abstract onDrag(x: number): void;

  abstract onDragStart(x: number, pixelBounds?: [number, number]): void;

  protected updateGlobals(tStart: number, tEnd: number) {
    const vizTime = new TimeSpan(tStart, tEnd);
    globals.frontendLocalState.updateVisibleTime(vizTime);
    globals.rafScheduler.scheduleRedraw();
  }
}
